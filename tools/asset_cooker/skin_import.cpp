#include "skin_import.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>

#include "gltf.hpp"
#include "p2e/skin.h"
#include "project.hpp"

namespace fs = std::filesystem;

namespace p2e {
namespace {

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

// A 3x4 affine matrix, column major.
using Affine = std::array<double, 12>;
using Quat = std::array<double, 4>; // x, y, z, w

Affine compose(const Affine& a, const Affine& b)
{
    Affine out{};
    for (int column = 0; column < 4; column++) {
        for (int row = 0; row < 3; row++)
            out[3 * column + row] = a[row] * b[3 * column] + a[3 + row] * b[3 * column + 1] + a[6 + row] * b[3 * column + 2];
    }
    for (int row = 0; row < 3; row++) out[9 + row] += a[9 + row];
    return out;
}

Quat normalized(Quat q)
{
    const double length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(length > 1e-12)) return {0, 0, 0, 1};
    for (double& v : q) v /= length;
    return q;
}

Affine fromTrs(const std::array<double, 3>& t, const Quat& q, const std::array<double, 3>& s)
{
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    return {(1 - 2 * (y * y + z * z)) * s[0], 2 * (x * y + z * w) * s[0], 2 * (x * z - y * w) * s[0],
            2 * (x * y - z * w) * s[1], (1 - 2 * (x * x + z * z)) * s[1], 2 * (y * z + x * w) * s[1],
            2 * (x * z + y * w) * s[2], 2 * (y * z - x * w) * s[2], (1 - 2 * (x * x + y * y)) * s[2],
            t[0], t[1], t[2]};
}

// The quaternion of a rotation matrix given by its columns.
Quat rotationOf(const Affine& m)
{
    const double m00 = m[0], m10 = m[1], m20 = m[2], m01 = m[3], m11 = m[4], m21 = m[5], m02 = m[6], m12 = m[7], m22 = m[8];
    Quat q;
    const double trace = m00 + m11 + m22;
    if (trace > 0) {
        const double s = std::sqrt(trace + 1) * 2;
        q = {(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, s / 4};
    } else if (m00 > m11 && m00 > m22) {
        const double s = std::sqrt(1 + m00 - m11 - m22) * 2;
        q = {s / 4, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s};
    } else if (m11 > m22) {
        const double s = std::sqrt(1 + m11 - m00 - m22) * 2;
        q = {(m01 + m10) / s, s / 4, (m12 + m21) / s, (m02 - m20) / s};
    } else {
        const double s = std::sqrt(1 + m22 - m00 - m11) * 2;
        q = {(m02 + m20) / s, (m12 + m21) / s, s / 4, (m10 - m01) / s};
    }
    return normalized(q);
}

// Splits a matrix into a rigid part and one positive scale. False if it has
// another kind of scale or a shear.
bool rigid(const Affine& m, Affine& out, double& scale)
{
    double length[3];
    for (int c = 0; c < 3; c++) length[c] = std::sqrt(m[3 * c] * m[3 * c] + m[3 * c + 1] * m[3 * c + 1] + m[3 * c + 2] * m[3 * c + 2]);
    scale = (length[0] + length[1] + length[2]) / 3;
    if (!(scale > 1e-6 && scale < 1e6)) return false;
    for (int c = 0; c < 3; c++)
        if (std::fabs(length[c] - scale) > 0.002 * scale) return false;
    for (int a = 0; a < 3; a++) {
        const int b = (a + 1) % 3;
        const double dot = m[3 * a] * m[3 * b] + m[3 * a + 1] * m[3 * b + 1] + m[3 * a + 2] * m[3 * b + 2];
        if (std::fabs(dot) > 0.002 * scale * scale) return false;
    }
    const double det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[3] * (m[1] * m[8] - m[2] * m[7]) + m[6] * (m[1] * m[5] - m[2] * m[4]);
    if (det <= 0) return false;
    out = m;
    for (int i = 0; i < 9; i++) out[i] /= scale;
    return true;
}

// local = parent^-1 * child, both rigid.
Affine relative(const Affine& parent, const Affine& child)
{
    Affine out{};
    for (int column = 0; column < 3; column++)
        for (int row = 0; row < 3; row++)
            out[3 * column + row] = parent[3 * row] * child[3 * column] + parent[3 * row + 1] * child[3 * column + 1] +
                                    parent[3 * row + 2] * child[3 * column + 2];
    for (int row = 0; row < 3; row++)
        out[9 + row] = parent[3 * row] * (child[9] - parent[9]) + parent[3 * row + 1] * (child[10] - parent[10]) +
                       parent[3 * row + 2] * (child[11] - parent[11]);
    return out;
}

// One channel's value at a time, as glTF defines it.
struct Track {
    std::vector<float> times;
    std::vector<std::array<double, 4>> values; // cubic: in tangent, value, out tangent per key
    cgltf_interpolation_type how = cgltf_interpolation_type_linear;
    int components = 3;

    std::array<double, 4> at(double t) const
    {
        const bool cubic = how == cgltf_interpolation_type_cubic_spline;
        const auto value = [&](std::size_t key) { return values[cubic ? key * 3 + 1 : key]; };
        if (t <= times.front()) return value(0);
        if (t >= times.back()) return value(times.size() - 1);
        // Compared as doubles: rounded to float, a time just short of the last key would equal it.
        const auto later = [](double time, float key) { return time < key; };
        const std::size_t next = static_cast<std::size_t>(std::upper_bound(times.begin(), times.end(), t, later) - times.begin());
        const std::size_t i = next - 1;
        if (how == cgltf_interpolation_type_step) return value(i);
        const double span = times[next] - times[i];
        const double k = span > 0 ? (t - times[i]) / span : 0;
        std::array<double, 4> a = value(i), b = value(next), out{};
        if (cubic) {
            const double k2 = k * k, k3 = k2 * k;
            for (int c = 0; c < components; c++)
                out[c] = (2 * k3 - 3 * k2 + 1) * a[c] + (k3 - 2 * k2 + k) * span * values[i * 3 + 2][c] +
                         (-2 * k3 + 3 * k2) * b[c] + (k3 - k2) * span * values[next * 3][c];
        } else if (components == 4) { // spherical, on the shorter arc
            double dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
            const double sign = dot < 0 ? -1 : 1;
            dot = std::fabs(dot);
            double from = 1 - k, to = k;
            if (dot < 0.9995) {
                const double angle = std::acos(std::min(dot, 1.0));
                from = std::sin((1 - k) * angle) / std::sin(angle);
                to = std::sin(k * angle) / std::sin(angle);
            }
            for (int c = 0; c < 4; c++) out[c] = a[c] * from + b[c] * sign * to;
        } else {
            for (int c = 0; c < components; c++) out[c] = a[c] + (b[c] - a[c]) * k;
        }
        return out;
    }
};

struct NodeTracks {
    const Track *translation = nullptr, *rotation = nullptr, *scale = nullptr;
};
using Pose = std::map<const cgltf_node*, NodeTracks>;

Affine localOf(const cgltf_node& node, const Pose& pose, double t)
{
    const auto it = pose.find(&node);
    if (it == pose.end() && node.has_matrix) {
        const float* m = node.matrix;
        return {m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10], m[12], m[13], m[14]};
    }
    std::array<double, 3> translation{node.translation[0], node.translation[1], node.translation[2]},
        scale{node.scale[0], node.scale[1], node.scale[2]};
    Quat rotation{node.rotation[0], node.rotation[1], node.rotation[2], node.rotation[3]};
    if (it != pose.end()) {
        if (const Track* track = it->second.translation) {
            const auto v = track->at(t);
            translation = {v[0], v[1], v[2]};
        }
        if (const Track* track = it->second.rotation) rotation = track->at(t);
        if (const Track* track = it->second.scale) {
            const auto v = track->at(t);
            scale = {v[0], v[1], v[2]};
        }
    }
    return fromTrs(translation, normalized(rotation), scale);
}

Affine globalOf(const cgltf_node* node, const Pose& pose, double t)
{
    Affine m = localOf(*node, pose, t);
    int depth = 0;
    for (const cgltf_node* p = node->parent; p; p = p->parent) {
        if (++depth > 256) fail("glTF node tree is too deep or has a cycle.");
        m = compose(localOf(*p, pose, t), m);
    }
    return m;
}

Track readTrack(const cgltf_animation_sampler& sampler, int components, const std::string& name)
{
    Track out;
    out.how = sampler.interpolation;
    out.components = components;
    const std::size_t keys = sampler.input ? sampler.input->count : 0;
    const std::size_t per = out.how == cgltf_interpolation_type_cubic_spline ? 3 : 1;
    if (!keys || keys > 100000 || !sampler.output || sampler.output->count != keys * per)
        fail(name + ": an animation has inconsistent keys.");
    for (std::size_t i = 0; i < keys; i++) {
        float time = 0;
        if (!cgltf_accessor_read_float(sampler.input, i, &time, 1) || !(time >= 0 && time <= 3600) ||
            (i && !(time >= out.times.back())))
            fail(name + ": animation times must rise from 0.");
        out.times.push_back(time);
    }
    for (std::size_t i = 0; i < keys * per; i++) {
        float v[4] = {0, 0, 0, 0};
        if (!cgltf_accessor_read_float(sampler.output, i, v, static_cast<cgltf_size>(components)))
            fail(name + ": an animation value cannot be read.");
        for (float f : v)
            if (!(std::fabs(f) < 1e9f)) fail(name + ": an animation value is not finite.");
        out.values.push_back({v[0], v[1], v[2], v[3]});
    }
    return out;
}

std::string number(std::size_t n) { return std::to_string(n); }

} // namespace

SkinImport loadSkin(const fs::path& file, const std::string& name)
{
    SkinImport out;
    const auto refuse = [&](const std::string& why) {
        out.problem = why;
        out.joints.clear();
        return out;
    };
    std::string extension = file.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (extension != ".gltf" && extension != ".glb") return refuse("has no skin: only glTF meshes can be skinned");
    const std::string bytes = readFile(file);
    const Gltf data = parseGltf(file, bytes);
    if (!loadBuffers(file, data.get())) fail(name + ": the glTF data is missing or inconsistent.");
    if (data->skins_count == 0) return refuse("has no skin");
    out.skinned = true;
    if (data->skins_count != 1) return refuse("has " + number(data->skins_count) + " skins; a skinned mesh needs exactly one");
    const cgltf_skin& skin = data->skins[0];
    out.jointCount = skin.joints_count;

    for (std::size_t n = 0; n < data->nodes_count; n++) {
        const cgltf_node& node = data->nodes[n];
        if (!node.mesh) continue;
        if (!node.skin) return refuse("has a mesh that does not use the skin");
        for (std::size_t p = 0; p < node.mesh->primitives_count; p++)
            if (node.mesh->primitives[p].targets_count) return refuse("has morph targets, which skinned meshes cannot use");
    }

    const std::size_t count = skin.joints_count;
    if (!count) return refuse("has a skin without joints");
    if (count > P2E_MAX_JOINTS)
        return refuse("has " + number(count) + " joints; a skin has at most " + number(P2E_MAX_JOINTS));

    // Parents before children: by how many joints are above each one.
    std::map<const cgltf_node*, std::size_t> jointOf;
    for (std::size_t j = 0; j < count; j++)
        if (!jointOf.emplace(skin.joints[j], j).second) fail(name + ": a joint is listed twice in the skin.");
    std::vector<int> parent(count, -1), depth(count, 0);
    for (std::size_t j = 0; j < count; j++) {
        int steps = 0;
        for (const cgltf_node* p = skin.joints[j]->parent; p; p = p->parent) {
            if (++steps > 256) fail(name + ": glTF node tree is too deep or has a cycle.");
            const auto it = jointOf.find(p);
            if (it == jointOf.end()) continue;
            if (parent[j] < 0) parent[j] = static_cast<int>(it->second);
            depth[j]++;
        }
    }
    std::vector<std::size_t> order(count);
    for (std::size_t j = 0; j < count; j++) order[j] = j;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return depth[a] < depth[b]; });
    out.remap.assign(count, 0);
    for (std::size_t i = 0; i < count; i++) out.remap[order[i]] = static_cast<std::uint8_t>(i);

    // The nodes whose animation moves a joint: the joints and what is above them.
    std::set<const cgltf_node*> moving;
    for (std::size_t j = 0; j < count; j++)
        for (const cgltf_node* p = skin.joints[j]; p && moving.insert(p).second; p = p->parent) {}

    struct Clip {
        std::string name;
        std::vector<Track> tracks;
        Pose pose;
        double length = 0;
    };
    std::vector<Clip> clips;
    clips.reserve(P2E_MAX_SKIN_CLIPS); // a track must not move once a pose points at it
    std::set<std::uint32_t> hashes;
    std::size_t totalFrames = 0;
    for (std::size_t a = 0; a < data->animations_count; a++) {
        const cgltf_animation& animation = data->animations[a];
        Clip clip;
        clip.name = animation.name && animation.name[0] ? animation.name : "animation" + number(a);
        std::vector<std::pair<const cgltf_animation_channel*, std::size_t>> used;
        clip.tracks.reserve(animation.channels_count);
        for (std::size_t c = 0; c < animation.channels_count; c++) {
            const cgltf_animation_channel& channel = animation.channels[c];
            if (!channel.target_node || !moving.count(channel.target_node) || !channel.sampler) continue;
            const auto path = channel.target_path;
            if (path != cgltf_animation_path_type_translation && path != cgltf_animation_path_type_rotation &&
                path != cgltf_animation_path_type_scale)
                continue;
            clip.tracks.push_back(readTrack(*channel.sampler, path == cgltf_animation_path_type_rotation ? 4 : 3, name));
            used.emplace_back(&channel, clip.tracks.size() - 1);
            clip.length = std::max<double>(clip.length, clip.tracks.back().times.back());
        }
        if (used.empty()) continue; // it moves something else
        for (const auto& [channel, at] : used) {
            NodeTracks& node = clip.pose[channel->target_node];
            const auto path = channel->target_path;
            (path == cgltf_animation_path_type_translation ? node.translation
             : path == cgltf_animation_path_type_rotation  ? node.rotation
                                                           : node.scale) = &clip.tracks[at];
        }
        if (clip.name.size() > 31) return refuse("has a clip name over 31 bytes: " + clip.name);
        if (!hashes.insert(p2e_hash(clip.name.c_str())).second) return refuse("has two clips named " + clip.name);
        out.clips.push_back(clip.name);
        if (clips.size() >= P2E_MAX_SKIN_CLIPS) return refuse("has more than " + number(P2E_MAX_SKIN_CLIPS) + " clips");
        const auto frames = static_cast<std::size_t>(std::ceil(clip.length * P2E_SKIN_RATE - 0.001)) + 1;
        totalFrames += frames;
        if (totalFrames > P2E_MAX_SKIN_FRAMES)
            return refuse("has more than " + number(P2E_MAX_SKIN_FRAMES) + " frames of animation at 30 per second (" +
                          number(P2E_MAX_SKIN_FRAMES / 30) + " seconds over all clips)");
        out.frames.push_back(static_cast<std::uint32_t>(frames));
        clips.push_back(std::move(clip));
    }

    // A joint keeps one scale in every pose: it is folded into the inverse bind
    // matrix, so that the clips need only rotations and translations.
    std::vector<double> scales(count, 0);
    const auto sample = [&](const Pose& pose, double t, std::vector<Affine>& global) -> bool {
        for (std::size_t i = 0; i < count; i++) {
            const std::size_t j = order[i];
            double scale = 1;
            if (!rigid(globalOf(skin.joints[j], pose, t), global[j], scale)) {
                out.problem = "has a joint with a shear or a different scale on each axis";
                return false;
            }
            if (!scales[j]) scales[j] = scale;
            else if (std::fabs(scale - scales[j]) > 0.002 * scales[j]) {
                out.problem = "animates scale, which skinned meshes cannot";
                return false;
            }
        }
        return true;
    };
    std::vector<Affine> global(count);
    for (std::size_t c = 0; c < clips.size(); c++) {
        for (std::uint32_t f = 0; f < out.frames[c]; f++) {
            if (!sample(clips[c].pose, std::min(f / static_cast<double>(P2E_SKIN_RATE), clips[c].length), global))
                return refuse(out.problem);
            for (std::size_t i = 0; i < count; i++) {
                const std::size_t j = order[i];
                const Affine local = parent[j] < 0 ? global[j] : relative(global[static_cast<std::size_t>(parent[j])], global[j]);
                const Quat q = rotationOf(local);
                for (double v : q) out.rotations.push_back(static_cast<std::int16_t>(std::lround(std::clamp(v, -1.0, 1.0) * 32767.0)));
                for (int k = 0; k < 3; k++) out.translations.push_back(static_cast<float>(local[9 + k]));
            }
        }
    }
    if (clips.empty() && !sample(Pose{}, 0, global)) return refuse(out.problem);

    const cgltf_accessor* bind = skin.inverse_bind_matrices;
    if (bind && (bind->count < count || bind->type != cgltf_type_mat4)) fail(name + ": the skin's inverse bind matrices do not match its joints.");
    out.joints.resize(count);
    out.jointNames.resize(count);
    for (std::size_t i = 0; i < count; i++) {
        const std::size_t j = order[i];
        const char* given = skin.joints[j]->name;
        out.jointNames[i] = given && given[0] ? given : "joint" + number(j);
        if (parent[j] < 0) out.roots++;
        float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        if (bind && !cgltf_accessor_read_float(bind, j, m, 16)) fail(name + ": an inverse bind matrix cannot be read.");
        P2eSkinJoint& joint = out.joints[i];
        joint = P2eSkinJoint{};
        joint.parent = parent[j] < 0 ? -1 : out.remap[static_cast<std::size_t>(parent[j])];
        for (int column = 0; column < 4; column++) {
            for (int row = 0; row < 3; row++) {
                const float v = static_cast<float>(m[4 * column + row] * scales[j]);
                if (!(std::fabs(v) < 1e9f)) fail(name + ": an inverse bind matrix is not finite.");
                joint.inverse_bind[3 * column + row] = v;
            }
        }
    }
    return out;
}

Bytes skinBlob(const SkinImport& skin, const std::vector<Vertex>& order)
{
    const std::size_t joints = skin.joints.size();
    std::vector<P2eSkinVertex> vertices;
    vertices.reserve(order.size());
    for (const Vertex& v : order) {
        P2eSkinVertex out{};
        for (int k = 0; k < 2; k++) {
            out.joint[k] = skin.remap.at(v.joints[k]);
            out.weight[k] = v.weights[k];
        }
        vertices.push_back(out);
    }
    std::vector<P2eSkinClip> clips;
    std::uint32_t frames = 0;
    for (std::size_t c = 0; c < skin.frames.size(); c++) {
        clips.push_back({p2e_hash(skin.clips[c].c_str()), skin.frames[c], frames, 0});
        frames += skin.frames[c];
    }

    P2eSkinHeader h{};
    h.magic = P2E_SKIN_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.joint_count = static_cast<std::uint32_t>(joints);
    h.vertex_count = static_cast<std::uint32_t>(vertices.size());
    h.clip_count = static_cast<std::uint32_t>(clips.size());
    h.frame_count = frames;
    Bytes b(sizeof h, 0);
    h.joint_offset = append(b, skin.joints.data(), joints);
    h.vertex_offset = append(b, vertices.data(), vertices.size());
    h.clip_offset = append(b, clips.data(), clips.size());
    h.rotation_offset = append(b, skin.rotations.data(), skin.rotations.size());
    h.translation_offset = append(b, skin.translations.data(), skin.translations.size());
    align(b);
    put(b, 0, h);

    // The sphere over the bind pose and every frame, posed as the runtime does:
    // the middle of their box, then the farthest point from it.
    std::vector<float> positions, normals(order.size() * 4, 0), skinned(order.size() * 4), turned(order.size() * 4);
    for (const Vertex& v : order) positions.insert(positions.end(), {v.position[0], v.position[1], v.position[2], 1});
    float palette[P2E_MAX_JOINTS][12];
    // Root motion keeps the root over the clip's first frame, so a frame that
    // has travelled is also posed there: an instance may use either.
    const auto travelled = [&](const P2eSkinClip& clip, std::uint32_t f) {
        const float* at = skin.translations.data() + 3 * joints * (clip.first_frame + f);
        const float* first = skin.translations.data() + 3 * joints * clip.first_frame;
        return at[0] != first[0] || at[2] != first[2];
    };
    const auto poses = [&](const auto& take) {
        take(positions);
        for (std::size_t c = 0; c < clips.size(); c++) {
            for (std::uint32_t f = 0; f < clips[c].frame_count; f++) {
                P2eSkinState state{};
                state.clip = static_cast<std::uint32_t>(c);
                state.time = f / P2E_SKIN_RATE;
                for (int locked = 0; locked < (travelled(clips[c], f) ? 2 : 1); locked++) {
                    state.flags = locked ? P2E_SKIN_ROOT_LOCKED : 0u;
                    p2e_skin_palette(b.data(), &state, palette);
                    p2e_skin_vertices(b.data(), palette, positions.data(), normals.data(), skinned.data(), turned.data());
                    take(skinned);
                }
            }
        }
    };
    std::array<float, 3> lo{3e38f, 3e38f, 3e38f}, hi{-3e38f, -3e38f, -3e38f};
    poses([&](const std::vector<float>& at) {
        for (std::size_t i = 0; i < at.size(); i += 4) {
            for (int k = 0; k < 3; k++) {
                lo[k] = std::min(lo[k], at[i + k]);
                hi[k] = std::max(hi[k], at[i + k]);
            }
        }
    });
    for (int k = 0; k < 3; k++) h.center[k] = (lo[k] + hi[k]) * 0.5f;
    float farthest = 0;
    poses([&](const std::vector<float>& at) {
        for (std::size_t i = 0; i < at.size(); i += 4) {
            float squared = 0;
            for (int k = 0; k < 3; k++) squared += (at[i + k] - h.center[k]) * (at[i + k] - h.center[k]);
            farthest = std::max(farthest, squared);
        }
    });
    /* A blend turns joints through poses between those of two frames, which can
     * reach a little past both. */
    h.radius = std::sqrt(farthest) * 1.25f;
    if (!(h.radius < 1e9f) || !std::isfinite(h.center[0] + h.center[1] + h.center[2])) fail("A skinned pose is not finite.");
    put(b, 0, h);
    return b;
}

} // namespace p2e
