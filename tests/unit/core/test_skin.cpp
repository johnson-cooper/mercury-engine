// Skeletal animation (C15): import and limits, the cooked data and its damaged
// forms, poses and skinned vertices against a reference computed here from the
// source glTF, and playback in a world.
#include <array>
#include <cstddef>
#include <cstring>
#include <functional>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include <cgltf.h>
#include <nlohmann/json.hpp>

#include "areas.hpp"
#include "harness.hpp"
#include "p2e/skin.h"

using json = nlohmann::json;

namespace {

const fs::path kFixture = fs::path(P2E_FIXTURE_DIR) / "skin" / "character.gltf";

// --- A small skinned glTF to vary -------------------------------------------

struct Rig {
    int joints = 2, triangles = 1, skins = 1;
    // Per corner: four joints and weights, used by every triangle.
    std::array<std::array<int, 4>, 3> who{{{0, 0, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}}};
    std::array<std::array<float, 4>, 3> share{{{1, 0, 0, 0}, {1, 0, 0, 0}, {0.5f, 0.5f, 0, 0}}};
    struct Clip {
        std::string name;
        float length = 1;
        float scale = 0; // not 0: joint 1 grows to this
    };
    std::vector<Clip> clips{{"move"}};
    bool morph = false, plainMesh = false;
    std::array<float, 3> jointScale{1, 1, 1};
};

void writeRig(const fs::path& file, const Rig& rig)
{
    std::string bin;
    json views = json::array(), accessors = json::array();
    const auto add = [&](const void* data, std::size_t bytes, int component, std::size_t count, const char* type) {
        views.push_back({{"buffer", 0}, {"byteOffset", bin.size()}, {"byteLength", bytes}});
        bin.append(static_cast<const char*>(data), bytes);
        while (bin.size() % 4) bin += '\0';
        accessors.push_back({{"bufferView", views.size() - 1}, {"componentType", component}, {"count", count}, {"type", type}});
        return accessors.size() - 1;
    };
    std::vector<float> positions, weights;
    std::vector<std::uint8_t> joints;
    for (int t = 0; t < rig.triangles; t++) {
        const float x = static_cast<float>(t % 64), y = static_cast<float>(t / 64);
        for (const auto& p : {std::array<float, 3>{x, y, 0}, {x + 0.5f, y, 0}, {x, y + 0.5f, 0}})
            positions.insert(positions.end(), p.begin(), p.end());
        for (int c = 0; c < 3; c++) {
            for (int k = 0; k < 4; k++) {
                joints.push_back(static_cast<std::uint8_t>(rig.who[c][k]));
                weights.push_back(rig.share[c][k]);
            }
        }
    }
    const std::size_t corners = positions.size() / 3;
    const auto position = add(positions.data(), positions.size() * 4, 5126, corners, "VEC3");
    accessors[position]["min"] = {0, 0, 0};
    accessors[position]["max"] = {64, 64, 0};
    json primitive = {{"attributes",
                       {{"POSITION", position},
                        {"JOINTS_0", add(joints.data(), joints.size(), 5121, corners, "VEC4")},
                        {"WEIGHTS_0", add(weights.data(), weights.size() * 4, 5126, corners, "VEC4")}}}};
    if (rig.morph) primitive["targets"] = {{{"POSITION", position}}};

    json nodes = json::array();
    for (int j = 0; j < rig.joints; j++) {
        json node = {{"name", "joint" + std::to_string(j)}, {"translation", {0, 1, 0}}};
        if (j + 1 < rig.joints) node["children"] = {j + 1};
        if (j == 1) node["scale"] = rig.jointScale;
        nodes.push_back(node);
    }
    nodes.push_back({{"mesh", 0}, {"skin", 0}});
    json scene = {0, rig.joints};
    json meshes = {{{"primitives", {primitive}}}};
    if (rig.plainMesh) {
        nodes.push_back({{"mesh", 0}});
        scene.push_back(nodes.size() - 1);
    }
    json list = json::array();
    for (int j = 0; j < rig.joints; j++) list.push_back(j);
    json skins = json::array();
    for (int s = 0; s < rig.skins; s++) skins.push_back({{"joints", list}});
    json animations = json::array();
    for (const auto& clip : rig.clips) {
        const float times[2] = {0, clip.length};
        const float moves[6] = {0, 1, 0, 0, 2, 0};
        const float scales[6] = {1, 1, 1, clip.scale, clip.scale, clip.scale};
        const auto input = add(times, sizeof times, 5126, 2, "SCALAR");
        accessors[input]["min"] = {0};
        accessors[input]["max"] = {clip.length};
        json samplers = {{{"input", input}, {"output", add(moves, sizeof moves, 5126, 2, "VEC3")}}};
        json channels = {{{"sampler", 0}, {"target", {{"node", rig.joints - 1}, {"path", "translation"}}}}};
        if (clip.scale != 0) {
            samplers.push_back({{"input", input}, {"output", add(scales, sizeof scales, 5126, 2, "VEC3")}});
            channels.push_back({{"sampler", 1}, {"target", {{"node", 1}, {"path", "scale"}}}});
        }
        json animation = {{"samplers", samplers}, {"channels", channels}};
        if (!clip.name.empty()) animation["name"] = clip.name;
        animations.push_back(animation);
    }
    const std::string binName = file.stem().string() + ".bin";
    json document = {{"asset", {{"version", "2.0"}}}, {"scene", 0}, {"scenes", {{{"nodes", scene}}}},
                     {"nodes", nodes}, {"meshes", meshes}, {"skins", skins}, {"accessors", accessors},
                     {"bufferViews", views}, {"buffers", {{{"byteLength", bin.size()}, {"uri", binName}}}}};
    if (!animations.empty()) document["animations"] = animations;
    p2e::writeFileAtomic(file.parent_path() / binName, bin);
    p2e::writeFileAtomic(file, document.dump());
}

// --- Cooking ------------------------------------------------------------------

// A camera that looks at the origin and one entity per skinned instance.
p2e::Scene sceneWith(p2e::Id mesh, int count = 1)
{
    p2e::Scene scene = p2e::starterScene();
    scene.entities.resize(1); // the camera
    scene.entities[0].transform3d->position = {0, 1, 4};
    scene.entities[0].transform3d->rotation = {0, 0, 0};
    for (int i = 0; i < count; i++) {
        p2e::Entity e;
        e.id = 1000 + static_cast<p2e::Id>(i);
        e.name = "Hero" + std::to_string(i);
        e.transform3d.emplace();
        e.transform3d->position = {static_cast<float>(i) * 0.01f, 0, 0};
        e.mesh.emplace();
        e.mesh->mesh = mesh;
        e.skin.emplace();
        scene.entities.push_back(std::move(e));
    }
    return scene;
}

struct Opened {
    p2e::CookResult cooked;
    std::vector<Block> data;
    P2ePak pak{};
    bool ok = false;

    const P2eSceneHeader* scene() const
    {
        return static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, pak.header->startup_scene));
    }
    std::uint32_t entry(std::uint32_t type) const
    {
        for (std::uint32_t i = 0; i < pak.header->asset_count; i++)
            if (pak.entries[i].type == type) return i;
        return P2E_NONE;
    }
    const P2eSkinHeader* skin() const
    {
        const std::uint32_t i = entry(P2E_ASSET_SKIN);
        return i == P2E_NONE ? nullptr : static_cast<const P2eSkinHeader*>(p2e_pak_blob(&pak, i));
    }
    std::uint32_t skinned() const { return scene()->section[P2E_SEC_SKIN].count; }
};

void open(Opened& out, p2e::CookResult cooked)
{
    out.cooked = std::move(cooked);
    out.data = aligned(out.cooked.pak);
    out.ok = p2e_pak_open(&out.pak, out.data.data(), out.cooked.pak.size()) == P2E_OK;
}

bool mentions(const std::vector<std::string>& messages, const std::string& a, const std::string& b)
{
    for (const auto& m : messages)
        if (m.find(a) != std::string::npos && m.find(b) != std::string::npos) return true;
    return false;
}

bool throwsNaming(const std::function<void()>& call, const std::string& a, const std::string& b)
{
    try {
        call();
    } catch (const std::exception& e) {
        return std::string(e.what()).find(a) != std::string::npos && std::string(e.what()).find(b) != std::string::npos;
    }
    return false;
}

// --- The reference ------------------------------------------------------------

// Everything below is computed from the glTF alone, as contract C15 words it: a
// joint's pose relative to its parent joint, sampled at 30 Hz; between frames
// linear translation and normalized linear rotation on the shorter arc; a blend
// the same between two clips' poses.
using M4 = std::array<double, 16>; // column major

M4 times(const M4& a, const M4& b)
{
    M4 r{};
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++)
            for (int k = 0; k < 4; k++) r[c * 4 + row] += a[k * 4 + row] * b[c * 4 + k];
    return r;
}

M4 inverseAffine(const M4& m)
{
    const double a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], i = m[10];
    const double det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    M4 r{};
    r[0] = (e * i - f * h) / det, r[4] = (c * h - b * i) / det, r[8] = (b * f - c * e) / det;
    r[1] = (f * g - d * i) / det, r[5] = (a * i - c * g) / det, r[9] = (c * d - a * f) / det;
    r[2] = (d * h - e * g) / det, r[6] = (b * g - a * h) / det, r[10] = (a * e - b * d) / det;
    for (int row = 0; row < 3; row++) r[12 + row] = -(r[row] * m[12] + r[4 + row] * m[13] + r[8 + row] * m[14]);
    r[15] = 1;
    return r;
}

struct Trs {
    std::array<double, 3> t;
    std::array<double, 4> q;
    double s;
};

M4 matrix(const std::array<double, 3>& t, const std::array<double, 4>& q, const std::array<double, 3>& s)
{
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    return {(1 - 2 * (y * y + z * z)) * s[0], 2 * (x * y + z * w) * s[0], 2 * (x * z - y * w) * s[0], 0,
            2 * (x * y - z * w) * s[1], (1 - 2 * (x * x + z * z)) * s[1], 2 * (y * z + x * w) * s[1], 0,
            2 * (x * z + y * w) * s[2], 2 * (y * z - x * w) * s[2], (1 - 2 * (x * x + y * y)) * s[2], 0,
            t[0], t[1], t[2], 1};
}

std::array<double, 4> unit(std::array<double, 4> q)
{
    const double n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (double& v : q) v /= n;
    return q;
}

std::array<double, 4> nlerp(const std::array<double, 4>& a, std::array<double, 4> b, double k)
{
    if (a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0)
        for (double& v : b) v = -v;
    std::array<double, 4> r;
    for (int i = 0; i < 4; i++) r[i] = a[i] + (b[i] - a[i]) * k;
    return unit(r);
}

Trs decompose(const M4& m)
{
    Trs out;
    out.s = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    double r[9];
    for (int c = 0; c < 3; c++)
        for (int row = 0; row < 3; row++) r[c * 3 + row] = m[c * 4 + row] / out.s;
    // The largest of the four squares keeps the division well away from zero.
    const double m00 = r[0], m11 = r[4], m22 = r[8];
    const double squares[4] = {1 + m00 - m11 - m22, 1 - m00 + m11 - m22, 1 - m00 - m11 + m22, 1 + m00 + m11 + m22};
    int best = 0;
    for (int i = 1; i < 4; i++)
        if (squares[i] > squares[best]) best = i;
    const double h = std::sqrt(squares[best]) / 2, d = 4 * h;
    if (best == 3) out.q = {(r[5] - r[7]) / d, (r[6] - r[2]) / d, (r[1] - r[3]) / d, h};
    else if (best == 0) out.q = {h, (r[3] + r[1]) / d, (r[6] + r[2]) / d, (r[5] - r[7]) / d};
    else if (best == 1) out.q = {(r[3] + r[1]) / d, h, (r[7] + r[5]) / d, (r[6] - r[2]) / d};
    else out.q = {(r[6] + r[2]) / d, (r[7] + r[5]) / d, h, (r[1] - r[3]) / d};
    out.q = unit(out.q);
    out.t = {m[12], m[13], m[14]};
    return out;
}

struct Source {
    struct Free {
        void operator()(cgltf_data* d) const { cgltf_free(d); }
    };
    std::unique_ptr<cgltf_data, Free> data;
    std::string bytes;
    std::vector<const cgltf_node*> joints; // the skin's order
    std::vector<int> parent;               // index into joints, or -1
    std::vector<M4> inverseBind;
    struct Corner {
        std::array<float, 3> position, normal;
        std::array<float, 2> uv;
        std::array<unsigned, 2> joint;
        std::array<double, 2> weight;
    };
    std::map<std::array<float, 8>, Corner> corners; // by position, normal, uv

    explicit Source(const fs::path& file)
    {
        std::ifstream in(file, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), {});
        cgltf_options options{};
        cgltf_data* raw = nullptr;
        if (cgltf_parse(&options, bytes.data(), bytes.size(), &raw) != cgltf_result_success) return;
        data.reset(raw);
        if (cgltf_load_buffers(&options, raw, file.string().c_str()) != cgltf_result_success) return;
        const cgltf_skin& skin = raw->skins[0];
        for (std::size_t j = 0; j < skin.joints_count; j++) joints.push_back(skin.joints[j]);
        for (const cgltf_node* joint : joints) {
            int found = -1;
            for (const cgltf_node* p = joint->parent; p && found < 0; p = p->parent)
                for (std::size_t j = 0; j < joints.size(); j++)
                    if (joints[j] == p) found = static_cast<int>(j);
            parent.push_back(found);
        }
        for (std::size_t j = 0; j < joints.size(); j++) {
            float m[16];
            cgltf_accessor_read_float(skin.inverse_bind_matrices, j, m, 16);
            M4 d;
            for (int i = 0; i < 16; i++) d[i] = m[i];
            inverseBind.push_back(d);
        }
        const cgltf_primitive& primitive = raw->meshes[0].primitives[0];
        std::map<int, const cgltf_accessor*> at;
        for (std::size_t a = 0; a < primitive.attributes_count; a++)
            at[primitive.attributes[a].type] = primitive.attributes[a].data;
        for (std::size_t i = 0; i < at[cgltf_attribute_type_position]->count; i++) {
            Corner c{};
            cgltf_accessor_read_float(at[cgltf_attribute_type_position], i, c.position.data(), 3);
            cgltf_accessor_read_float(at[cgltf_attribute_type_normal], i, c.normal.data(), 3);
            cgltf_accessor_read_float(at[cgltf_attribute_type_texcoord], i, c.uv.data(), 2);
            cgltf_uint who[4];
            float share[4];
            cgltf_accessor_read_uint(at[cgltf_attribute_type_joints], i, who, 4);
            cgltf_accessor_read_float(at[cgltf_attribute_type_weights], i, share, 4);
            // The fixture has at most two influences. Cooked weights are bytes:
            // the smaller one, or of equal ones the higher joint, is rounded.
            const bool swapped = share[1] > share[0] || (share[1] == share[0] && who[1] < who[0]);
            const int big = swapped ? 1 : 0, small = 1 - big;
            const double second = std::lround(share[small] / (share[0] + share[1]) * 255.0f) / 255.0;
            c.joint = {who[big], second > 0 ? who[small] : who[big]};
            c.weight = {1 - second, second};
            corners[{c.position[0], c.position[1], c.position[2], c.normal[0], c.normal[1], c.normal[2], c.uv[0], c.uv[1]}] = c;
        }
    }

    const cgltf_animation* animation(const char* name) const
    {
        for (std::size_t a = 0; a < data->animations_count; a++)
            if (std::string(data->animations[a].name) == name) return &data->animations[a];
        return nullptr;
    }

    double length(const cgltf_animation& animation) const
    {
        double longest = 0;
        for (std::size_t s = 0; s < animation.samplers_count; s++) {
            float t = 0;
            cgltf_accessor_read_float(animation.samplers[s].input, animation.samplers[s].input->count - 1, &t, 1);
            longest = std::max<double>(longest, t);
        }
        return longest;
    }

    std::array<double, 4> value(const cgltf_animation_sampler& s, double t, int size) const
    {
        const bool cubic = s.interpolation == cgltf_interpolation_type_cubic_spline;
        const auto time = [&](std::size_t i) {
            float v = 0;
            cgltf_accessor_read_float(s.input, i, &v, 1);
            return static_cast<double>(v);
        };
        const auto read = [&](std::size_t i) {
            float v[4] = {};
            cgltf_accessor_read_float(s.output, i, v, static_cast<cgltf_size>(size));
            return std::array<double, 4>{v[0], v[1], v[2], v[3]};
        };
        const auto key = [&](std::size_t i) { return read(cubic ? i * 3 + 1 : i); };
        const std::size_t last = s.input->count - 1;
        if (t <= time(0)) return key(0);
        if (t >= time(last)) return key(last);
        std::size_t i = 0;
        while (time(i + 1) <= t) i++;
        if (s.interpolation == cgltf_interpolation_type_step) return key(i);
        const double span = time(i + 1) - time(i), k = (t - time(i)) / span;
        auto a = key(i), b = key(i + 1);
        std::array<double, 4> r{};
        if (cubic) {
            const auto out = read(i * 3 + 2), into = read((i + 1) * 3);
            const double k2 = k * k, k3 = k2 * k;
            for (int c = 0; c < size; c++)
                r[c] = (2 * k3 - 3 * k2 + 1) * a[c] + span * (k3 - 2 * k2 + k) * out[c] + (3 * k2 - 2 * k3) * b[c] +
                       span * (k3 - k2) * into[c];
            return size == 4 ? unit(r) : r;
        }
        if (size == 4) { // spherical
            double dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
            if (dot < 0) {
                for (double& v : b) v = -v;
                dot = -dot;
            }
            if (dot > 0.9995) return nlerp(a, b, k);
            const double angle = std::acos(dot);
            for (int c = 0; c < 4; c++) r[c] = (std::sin((1 - k) * angle) * a[c] + std::sin(k * angle) * b[c]) / std::sin(angle);
            return r;
        }
        for (int c = 0; c < size; c++) r[c] = a[c] + (b[c] - a[c]) * k;
        return r;
    }

    M4 global(const cgltf_node* node, const cgltf_animation& animation, double t) const
    {
        std::array<double, 3> translation{node->translation[0], node->translation[1], node->translation[2]},
            scale{node->scale[0], node->scale[1], node->scale[2]};
        std::array<double, 4> rotation{node->rotation[0], node->rotation[1], node->rotation[2], node->rotation[3]};
        for (std::size_t c = 0; c < animation.channels_count; c++) {
            const cgltf_animation_channel& channel = animation.channels[c];
            if (channel.target_node != node) continue;
            const int size = channel.target_path == cgltf_animation_path_type_rotation ? 4 : 3;
            const auto v = value(*channel.sampler, t, size);
            if (size == 4) rotation = unit(v);
            else if (channel.target_path == cgltf_animation_path_type_translation) translation = {v[0], v[1], v[2]};
            else scale = {v[0], v[1], v[2]};
        }
        const M4 local = matrix(translation, rotation, scale);
        return node->parent ? times(global(node->parent, animation, t), local) : local;
    }

    // Every joint's pose relative to its parent joint at a time of a clip.
    std::vector<Trs> pose(const cgltf_animation& a, double time) const
    {
        const double end = length(a), frames = std::ceil(end * 30 - 0.001) + 1;
        const double f = std::clamp(time * 30, 0.0, frames - 1);
        const double i = std::min(std::floor(f + 1e-6), frames - 1), k = std::max(0.0, f - i);
        const auto at = [&](double frame) {
            const double t = std::min(frame / 30, end);
            std::vector<Trs> out;
            for (std::size_t j = 0; j < joints.size(); j++) {
                const M4 mine = global(joints[j], a, t);
                out.push_back(decompose(parent[j] < 0 ? mine : times(inverseAffine(global(joints[parent[j]], a, t)), mine)));
            }
            return out;
        };
        std::vector<Trs> first = at(i);
        const std::vector<Trs> second = at(std::min(i + 1, frames - 1));
        mix(first, second, k);
        return first;
    }

    static void mix(std::vector<Trs>& a, const std::vector<Trs>& b, double k)
    {
        for (std::size_t j = 0; j < a.size(); j++) {
            a[j].q = nlerp(a[j].q, b[j].q, k);
            for (int c = 0; c < 3; c++) a[j].t[c] += (b[j].t[c] - a[j].t[c]) * k;
        }
    }

    std::vector<M4> palette(const std::vector<Trs>& pose) const
    {
        std::vector<M4> world(joints.size()), out(joints.size());
        std::vector<bool> done(joints.size(), false);
        const std::function<const M4&(std::size_t)> solve = [&](std::size_t j) -> const M4& {
            if (!done[j]) {
                const M4 local = matrix(pose[j].t, pose[j].q, {pose[j].s, pose[j].s, pose[j].s});
                world[j] = parent[j] < 0 ? local : times(solve(static_cast<std::size_t>(parent[j])), local);
                done[j] = true;
            }
            return world[j];
        };
        for (std::size_t j = 0; j < joints.size(); j++) out[j] = times(solve(j), inverseBind[j]);
        return out;
    }
};

// The largest distance between the runtime's skinned vertices and the
// reference's, and between their normals.
struct Difference {
    double position = 0, normal = 0;
    bool matched = true;
};

Difference compare(const Source& source, const std::vector<Trs>& pose, const P2eMeshHeader* mesh, const float* skinned,
                   const float* turned)
{
    Difference out;
    const auto palette = source.palette(pose);
    const auto* base = reinterpret_cast<const std::uint8_t*>(mesh);
    const auto* positions = reinterpret_cast<const float*>(base + mesh->position_offset);
    const auto* uvs = reinterpret_cast<const float*>(base + mesh->uv_offset);
    const auto* normals = reinterpret_cast<const float*>(base + mesh->normal_offset);
    for (std::uint32_t v = 0; v < mesh->vertex_count; v++) {
        const float *p = positions + 4 * v, *n = normals + 4 * v;
        const auto it = source.corners.find({p[0], p[1], p[2], n[0], n[1], n[2], uvs[4 * v], uvs[4 * v + 1]});
        if (it == source.corners.end()) {
            out.matched = false;
            return out;
        }
        const Source::Corner& c = it->second;
        double at[3] = {}, facing[3] = {};
        for (int k = 0; k < 2; k++) {
            const M4& m = palette[c.joint[k]];
            for (int row = 0; row < 3; row++) {
                at[row] += c.weight[k] * (m[row] * p[0] + m[4 + row] * p[1] + m[8 + row] * p[2] + m[12 + row]);
                facing[row] += c.weight[k] * (m[row] * n[0] + m[4 + row] * n[1] + m[8 + row] * n[2]);
            }
        }
        const double length = std::sqrt(facing[0] * facing[0] + facing[1] * facing[1] + facing[2] * facing[2]);
        double d = 0, e = 0;
        for (int k = 0; k < 3; k++) {
            d += (at[k] - skinned[4 * v + k]) * (at[k] - skinned[4 * v + k]);
            e += (facing[k] / length - turned[4 * v + k]) * (facing[k] / length - turned[4 * v + k]);
        }
        out.position = std::max(out.position, std::sqrt(d));
        out.normal = std::max(out.normal, std::sqrt(e));
    }
    return out;
}

// --- A world ----------------------------------------------------------------

struct World {
    std::vector<Block> arena;
    P2eWorld world{};
    bool ok = false;

    explicit World(const P2ePak& pak)
    {
        arena.resize(p2e_world_memory(&pak, pak.header->startup_scene) / 16 + 1);
        ok = p2e_world_init(&world, &pak, pak.header->startup_scene, arena.data(), arena.size() * 16) == P2E_OK;
    }
    void steps(int n)
    {
        const P2eInput input{};
        for (int i = 0; i < n; i++) p2e_world_update(&world, 1.0f / 60.0f, &input);
    }
    std::uint32_t entity(int i) const { return static_cast<std::uint32_t>(i + 1); }
};

struct Drawn {
    int meshes = 0, skinned = 0, asked = 0;
    std::vector<std::vector<float>> streams;
    const float* bounds = nullptr;
};

void draw(const P2eWorld& world, Drawn& out, bool streams = true)
{
    out = Drawn{};
    out.streams.reserve(P2E_MAX_SKINNED);
    P2eRenderer r{};
    r.ctx = &out;
    r.set_view = [](void*, const P2eView*) {};
    r.draw_mesh = [](void* c, const P2eMeshDraw* m) {
        auto* d = static_cast<Drawn*>(c);
        d->meshes++;
        CHECK((m->positions != nullptr) == (m->normals != nullptr) && (m->positions != nullptr) == (m->bounds != nullptr));
        if (m->positions) d->skinned++, d->bounds = m->bounds;
    };
    r.draw_quads = [](void*, uint32_t, const P2eQuad*, uint32_t, const uint8_t*) {};
    r.draw_sprite = [](void*, const P2eSpriteDraw*) {};
    if (streams) {
        r.skin_streams = [](void* c, uint32_t vertices) -> float* {
            auto* d = static_cast<Drawn*>(c);
            d->asked++;
            d->streams.emplace_back(vertices * 8u);
            return d->streams.back().data();
        };
    }
    p2e_world_draw(&world, &r);
}

// --- Damage -------------------------------------------------------------------

// Opens a copy of the PAK with one value changed; true if it is refused.
template <typename T>
bool refused(const std::vector<std::uint8_t>& pak, std::size_t at, T value)
{
    std::vector<std::uint8_t> copy = pak;
    std::memcpy(copy.data() + at, &value, sizeof value);
    const auto data = aligned(copy);
    P2ePak opened{};
    return p2e_pak_open(&opened, data.data(), copy.size()) != P2E_OK;
}

} // namespace

void skinningTests(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir / "project", "Skinning");
    const p2e::Id hero = project.importAsset(kFixture);

    // --- Import and cooked data ----------------------------------------------
    Opened one;
    open(one, p2e::cook(project, sceneWith(hero)));
    CHECK(one.ok && one.cooked.blockers.empty() && one.cooked.warnings.empty());
    CHECK(one.ok && one.skin() && one.skinned() == 1);
    if (!one.ok || !one.skin()) return;
    const P2eSkinHeader* skin = one.skin();
    CHECK(one.pak.header->version == 11 && (one.pak.header->required_modules & (P2E_MODULE_3D | P2E_MODULE_SKINNING)) ==
                                               (P2E_MODULE_3D | P2E_MODULE_SKINNING));
    CHECK(skin->joint_count == 32 && skin->vertex_count == 1008 && skin->clip_count == 3 && skin->frame_count == 61 + 31 + 46);
    CHECK(p2e_skin_find(skin, p2e_hash("idle")) == 0 && p2e_skin_find(skin, p2e_hash("walk")) == 1 &&
          p2e_skin_find(skin, p2e_hash("wave")) == 2 && p2e_skin_find(skin, p2e_hash("run")) == P2E_NONE);
    const auto* mesh = static_cast<const P2eMeshHeader*>(p2e_pak_blob(&one.pak, one.entry(P2E_ASSET_MESH)));
    CHECK(mesh->vertex_count == 1008);
    // The skinned node's translation of 3 along x is ignored.
    CHECK(std::fabs(mesh->bounds_center[0]) < 0.05f);

    // --- Poses and vertices against the source --------------------------------
    const Source source(kFixture);
    CHECK(source.data && source.joints.size() == 32);
    if (!source.data) return;
    {
        const auto* base = reinterpret_cast<const std::uint8_t*>(mesh);
        const auto* positions = reinterpret_cast<const float*>(base + mesh->position_offset);
        const auto* normals = reinterpret_cast<const float*>(base + mesh->normal_offset);
        std::vector<float> out(skin->vertex_count * 4), turned(skin->vertex_count * 4);
        float palette[P2E_MAX_JOINTS][12];
        const char* names[] = {"idle", "walk", "wave"};
        double worst = 0, worstNormal = 0, outside = 0, moved = 0;
        const auto run = [&](const P2eSkinState& state, const std::vector<Trs>& pose) {
            p2e_skin_palette(skin, &state, palette);
            p2e_skin_vertices(skin, palette, positions, normals, out.data(), turned.data());
            const Difference d = compare(source, pose, mesh, out.data(), turned.data());
            CHECK(d.matched);
            worst = std::max(worst, d.position);
            worstNormal = std::max(worstNormal, d.normal);
            for (std::uint32_t v = 0; v < skin->vertex_count; v++) {
                double r = 0, m = 0;
                for (int k = 0; k < 3; k++) {
                    r += (out[4 * v + k] - skin->center[k]) * (out[4 * v + k] - skin->center[k]);
                    m += (out[4 * v + k] - positions[4 * v + k]) * (out[4 * v + k] - positions[4 * v + k]);
                }
                outside = std::max(outside, std::sqrt(r) - skin->radius);
                moved = std::max(moved, std::sqrt(m));
            }
        };
        for (std::uint32_t c = 0; c < 3; c++) {
            const cgltf_animation& a = *source.animation(names[c]);
            // Frame times and times between them, the end included.
            for (double time : {0.0, 0.1, 7 / 30.0, 0.25, 0.4833, 0.5, 14.5 / 30.0, 0.77, 0.999, source.length(a)}) {
                P2eSkinState state{};
                state.clip = c;
                state.time = static_cast<float>(time);
                run(state, source.pose(a, state.time));
            }
        }
        for (float weight : {0.25f, 0.5f, 0.9f}) { // blends between two clips
            P2eSkinState state{};
            state.clip = 2;
            state.time = 0.45f;
            state.from = 1;
            state.from_time = 0.31f;
            state.blend_length = 0.4f;
            state.blend_left = 0.4f * (1 - weight);
            std::vector<Trs> pose = source.pose(*source.animation("walk"), state.from_time);
            Source::mix(pose, source.pose(*source.animation("wave"), state.time), 1.0 - state.blend_left / state.blend_length);
            run(state, pose);
        }
        std::printf("skin: against the glTF, positions within %.6f, normals within %.6f; outside the sphere %.4f\n", worst,
                    worstNormal, outside);
        CHECK(worst < 0.0005 && worstNormal < 0.002);
        CHECK(outside <= 0 && moved > 0.3);
    }

    // --- Playback in a world ---------------------------------------------------
    {
        World a(one.pak), b(one.pak);
        CHECK(a.ok && b.ok);
        const std::uint32_t e = a.entity(0);
        P2eWorld* w = &a.world;
        CHECK(p2e_skin_clip(w, e) == p2e_hash("idle") && !p2e_skin_finished(w, e));
        a.steps(30);
        CHECK(std::fabs(w->skins[0].time - 0.5f) < 1e-5f);
        a.steps(120); // 2.5 s of a 2 s loop
        CHECK(std::fabs(w->skins[0].time - 0.5f) < 1e-4f);
        CHECK(!p2e_skin_play(w, e, p2e_hash("run"), 0, 1) && !p2e_skin_play(w, 0, p2e_hash("walk"), 0, 1) &&
              !p2e_skin_play(w, 99999, p2e_hash("walk"), 0, 1));
        CHECK(p2e_skin_clip(w, 0) == 0 && !p2e_skin_finished(w, 0) && !p2e_skin_set_speed(w, 0, 1));

        // A blend: both clips advance, then only the new one is left.
        CHECK(p2e_skin_play(w, e, p2e_hash("wave"), 0.5f, 0));
        CHECK(p2e_skin_clip(w, e) == p2e_hash("wave") && w->skins[0].time == 0 && w->skins[0].from == 0);
        a.steps(15);
        CHECK(std::fabs(w->skins[0].blend_left - 0.25f) < 1e-4f && std::fabs(w->skins[0].from_time - 0.75f) < 1e-4f);
        // Asking again in every step does not start it over.
        CHECK(p2e_skin_play(w, e, p2e_hash("wave"), 0.5f, 0) && std::fabs(w->skins[0].time - 0.25f) < 1e-4f);
        a.steps(15);
        CHECK(w->skins[0].blend_left == 0 && !p2e_skin_finished(w, e));
        a.steps(70); // past the end of 1.5 s
        CHECK(std::fabs(w->skins[0].time - 1.5f) < 1e-4f && p2e_skin_finished(w, e));
        CHECK(p2e_skin_play(w, e, p2e_hash("wave"), 0, 0) && w->skins[0].time == 0 && !p2e_skin_finished(w, e));

        CHECK(p2e_skin_set_speed(w, e, 2) && !p2e_skin_set_speed(w, e, -1) && !p2e_skin_set_speed(w, e, 17) &&
              !p2e_skin_set_speed(w, e, std::nanf("")));
        a.steps(15);
        CHECK(std::fabs(w->skins[0].time - 0.5f) < 1e-4f);
        CHECK(p2e_skin_set_speed(w, e, 0));
        a.steps(15);
        CHECK(std::fabs(w->skins[0].time - 0.5f) < 1e-4f);

        // A disabled entity holds; activating it starts it over.
        CHECK(p2e_skin_set_speed(w, e, 1));
        p2e_despawn(w, e);
        a.steps(30);
        CHECK(std::fabs(w->skins[0].time - 0.5f) < 1e-4f);
        p2e_activate(w, e);
        CHECK(w->skins[0].time == 0 && w->skins[0].speed == 1 && p2e_skin_clip(w, e) == p2e_hash("idle"));

        // The same steps and calls give the same state and the same vertices.
        World c(one.pak);
        for (World* each : {&b, &c}) {
            each->steps(40);
            p2e_skin_play(&each->world, e, p2e_hash("walk"), 0.3f, 1);
            each->steps(11);
        }
        CHECK(std::memcmp(b.world.skins, c.world.skins, sizeof(P2eSkinState)) == 0);
        Drawn first, second;
        draw(b.world, first);
        draw(c.world, second);
        CHECK(first.skinned == 1 && first.asked == 1 && first.meshes == 1 && first.streams == second.streams);
        CHECK(first.bounds && first.bounds[3] == skin->radius);
        CHECK(b.world.local_spheres[3] == skin->radius);
        draw(b.world, first, false); // a backend without room draws the bind pose
        CHECK(first.meshes == 1 && first.skinned == 0);
        // Outside the view nothing is posed or skinned.
        b.world.entities[e].position[0] = 500;
        b.steps(1);
        draw(b.world, first);
        CHECK(first.meshes == 0 && first.asked == 0);

        // The view side of a network client advances clips too.
        p2e_view_update(&c.world, 1.0f / 60.0f);
        CHECK(c.world.skins[0].time > b.world.skins[0].time - 0.02f);
    }

    // --- Authored settings -----------------------------------------------------
    {
        p2e::Scene scene = sceneWith(hero);
        scene.entities[1].skin = p2e::Skin{"wave", false, false, 0.5f};
        Opened authored;
        open(authored, p2e::cook(project, scene));
        World a(authored.pak);
        CHECK(p2e_skin_clip(&a.world, 1) == p2e_hash("wave"));
        a.steps(30);
        CHECK(a.world.skins[0].time == 0 && !p2e_skin_finished(&a.world, 1));
        CHECK(p2e_skin_play(&a.world, 1, p2e_hash("wave"), 0, 0));
        a.steps(30);
        CHECK(std::fabs(a.world.skins[0].time - 0.25f) < 1e-4f);

        // The component survives saving and loading the scene.
        p2e::saveScene(project, scene);
        const p2e::Scene loaded = p2e::loadScene(project);
        const auto& k = loaded.entities[1].skin;
        CHECK(k && k->clip == "wave" && !k->autoplay && !k->loop && k->speed == 0.5f);

        scene.entities[1].skin->clip = "run";
        CHECK(throwsNaming([&] { p2e::cook(project, scene); }, "Hero0", "no clip named run"));
        scene.entities[1].skin->clip = "";
        scene.entities[1].skin->speed = 20;
        CHECK(throwsNaming([&] { p2e::cook(project, scene); }, "Hero0", "animation speed"));
        scene.entities[1].skin->speed = 1;

        const unsigned features = project.features;
        project.features = p2e::withFeature(features, p2e::kFeatureSkinning, false);
        CHECK(throwsNaming([&] { p2e::cook(project, scene); }, "Hero0", "Skeletal animation"));
        CHECK(!(p2e::withFeature(features, p2e::kFeature3D, false) & p2e::kFeatureSkinning));
        CHECK(p2e::withFeature(0, p2e::kFeatureSkinning, true) == (p2e::kFeature3D | p2e::kFeatureSkinning));
        // Without the component the mesh is a static one and needs no feature.
        scene.entities[1].skin.reset();
        Opened still;
        open(still, p2e::cook(project, scene));
        CHECK(still.ok && !still.skin() && still.skinned() == 0 &&
              !(still.pak.header->required_modules & P2E_MODULE_SKINNING));
        project.features = features;
    }

    // --- Limits and refusals of a scene ----------------------------------------
    const auto blocked = [&](const p2e::Scene& scene, const std::string& who, const std::string& why, std::uint32_t kept) {
        Opened out;
        open(out, p2e::cook(project, scene));
        CHECK(out.ok); // the preview still draws it
        CHECK(mentions(out.cooked.blockers, who, why));
        CHECK(out.ok && out.skinned() == kept);
        if (!mentions(out.cooked.blockers, who, why))
            for (const auto& b : out.cooked.blockers) std::printf("  blocker: %s\n", b.c_str());
    };
    {
        p2e::Scene scene = sceneWith(hero);
        scene.entities[1].mesh->lods[0] = {p2e::kBuiltinCube, 10};
        blocked(scene, "Hero0", "levels of detail", 0);
        scene.entities[1].mesh->lods[0] = {};
        scene.entities[1].mesh->cullDistance = 50; // a range of sight is no level
        Opened far;
        open(far, p2e::cook(project, scene));
        CHECK(far.ok && far.cooked.blockers.empty() && far.skinned() == 1);
        scene.entities[1].mesh->cullDistance = 0;
        scene.entities[1].mesh->lighting = p2e::Lighting::Baked;
        blocked(scene, "Hero0", "baked light", 0);
        scene.entities[1].mesh->lighting = p2e::Lighting::Lit;

        // 12 of these fit in 12,288 vertices; the thirteenth does not.
        blocked(sceneWith(hero, 13), "Hero12", "12288 vertices together", 12);
        // Past half the limit the cooker says the frame rate is at risk.
        for (const int heroes : {6, 7}) {
            Opened crowd;
            open(crowd, p2e::cook(project, sceneWith(hero, heroes)));
            CHECK(crowd.ok && crowd.cooked.blockers.empty() && mentions(crowd.cooked.warnings, "", "60 Hz") == (heroes == 7));
        }

        scene.entities[1].collider.emplace();
        Opened solid;
        open(solid, p2e::cook(project, scene));
        CHECK(solid.ok && solid.entry(P2E_ASSET_COLLISION) == P2E_NONE &&
              mentions(solid.cooked.warnings, "Hero0", "static collision"));

        blocked(sceneWith(p2e::kBuiltinCube), "Hero0", "has no skin", 0);
    }

    // --- Limits and refusals of a file -----------------------------------------
    int number = 0;
    const auto import = [&](const Rig& rig) {
        const fs::path file = dir / ("rig" + std::to_string(number++) + ".gltf");
        writeRig(file, rig);
        return project.importAsset(file);
    };
    {
        Opened small;
        open(small, p2e::cook(project, sceneWith(import(Rig{}), 16)));
        CHECK(small.ok && small.cooked.blockers.empty() && small.skinned() == 16);
        blocked(sceneWith(import(Rig{}), 17), "Hero16", "at most 16 skinned", 16);

        const auto refusedFile = [&](const Rig& rig, const std::string& why) {
            const p2e::Id id = import(rig);
            blocked(sceneWith(id), "Hero0: rig" + std::to_string(number - 1), why, 0);
        };
        Rig rig;
        rig.joints = 32;
        Opened full;
        open(full, p2e::cook(project, sceneWith(import(rig))));
        CHECK(full.ok && full.cooked.blockers.empty() && full.skin()->joint_count == 32);
        rig.joints = 33;
        refusedFile(rig, "has 33 joints");
        rig = {};
        rig.skins = 2;
        refusedFile(rig, "has 2 skins");
        rig = {};
        rig.morph = true;
        refusedFile(rig, "morph targets");
        rig = {};
        rig.plainMesh = true;
        refusedFile(rig, "does not use the skin");
        rig = {};
        rig.clips = {{"grow", 1, 2}};
        refusedFile(rig, "animates scale");
        rig.clips = {{"same", 1, 1}}; // a scale channel that stays at 1 is none
        Opened same;
        open(same, p2e::cook(project, sceneWith(import(rig))));
        CHECK(same.ok && same.cooked.blockers.empty() && same.skinned() == 1);
        rig = {};
        rig.jointScale = {1, 2, 1};
        refusedFile(rig, "different scale on each axis");
        rig = {};
        rig.clips.assign(16, {});
        for (int i = 0; i < 16; i++) rig.clips[i] = {"c" + std::to_string(i), 0.1f};
        Opened sixteen;
        open(sixteen, p2e::cook(project, sceneWith(import(rig))));
        CHECK(sixteen.ok && sixteen.cooked.blockers.empty() && sixteen.skin()->clip_count == 16);
        rig.clips.push_back({"c16", 0.1f});
        refusedFile(rig, "more than 16 clips");
        rig = {};
        rig.clips = {{"long", 1199 / 30.0f}};
        Opened longest;
        open(longest, p2e::cook(project, sceneWith(import(rig))));
        CHECK(longest.ok && longest.cooked.blockers.empty() && longest.skin()->frame_count == 1200);
        rig.clips = {{"long", 1199 / 30.0f}, {"more", 0.0f}};
        refusedFile(rig, "1200 frames");
        rig = {};
        rig.clips = {{std::string(31, 'a'), 1}};
        Opened named;
        open(named, p2e::cook(project, sceneWith(import(rig))));
        CHECK(named.ok && named.cooked.blockers.empty());
        rig.clips = {{std::string(32, 'a'), 1}};
        refusedFile(rig, "31 bytes");
        rig.clips = {{"twice", 1}, {"twice", 1}};
        refusedFile(rig, "two clips named twice");
        rig = {};
        rig.triangles = 4097;
        refusedFile(rig, "12291 vertices");

        // No clips: a skin that holds its bind pose.
        rig = {};
        rig.clips.clear();
        Opened bind;
        open(bind, p2e::cook(project, sceneWith(import(rig))));
        CHECK(bind.ok && bind.cooked.blockers.empty() && bind.skin() && bind.skin()->clip_count == 0);
        World a(bind.pak);
        Drawn d;
        a.steps(5);
        draw(a.world, d);
        CHECK(d.meshes == 1 && d.skinned == 0 && !p2e_skin_play(&a.world, 1, p2e_hash("move"), 0, 1) &&
              p2e_skin_clip(&a.world, 1) == 0);

        // The two largest influences stay, renormalized; losing more than 0.05
        // of a corner is reported.
        rig = {};
        rig.joints = 4;
        rig.who = {{{0, 1, 2, 3}, {1, 0, 2, 3}, {0, 1, 2, 3}}};
        rig.share = {{{0.5f, 0.3f, 0.15f, 0.05f}, {0.6f, 0.36f, 0.02f, 0.02f}, {0.25f, 0.25f, 0.25f, 0.25f}}};
        Opened many;
        open(many, p2e::cook(project, sceneWith(import(rig))));
        CHECK(many.ok && many.skinned() == 1 && mentions(many.cooked.warnings, "rig", "2 vertex corners lose more than 0.05"));
        if (many.ok && many.skin()) {
            const auto* v = reinterpret_cast<const P2eSkinVertex*>(reinterpret_cast<const std::uint8_t*>(many.skin()) +
                                                                   many.skin()->vertex_offset);
            int found = 0;
            for (int i = 0; i < 3; i++) {
                if (v[i].joint[0] == 0 && v[i].joint[1] == 1 && v[i].weight[0] == 159 && v[i].weight[1] == 96) found++;
                if (v[i].joint[0] == 1 && v[i].joint[1] == 0 && v[i].weight[0] == 159 && v[i].weight[1] == 96) found++;
                if (v[i].joint[0] == 0 && v[i].joint[1] == 1 && v[i].weight[0] == 127 && v[i].weight[1] == 128) found++;
            }
            CHECK(found == 3);
        }
        // Damaged sources are errors, not limits.
        rig = {};
        rig.share[1] = {0, 0, 0, 0};
        CHECK(throwsNaming([&] { p2e::cook(project, sceneWith(import(rig))); }, "rig", "no joint weights"));
        rig = {};
        rig.who[1] = {7, 0, 0, 0};
        CHECK(throwsNaming([&] { p2e::cook(project, sceneWith(import(rig))); }, "rig", ""));
    }

    // --- Damaged cooked data ----------------------------------------------------
    {
        const std::vector<std::uint8_t>& pak = one.cooked.pak;
        const std::uint32_t entry = one.entry(P2E_ASSET_SKIN);
        const std::size_t blob = one.pak.entries[entry].offset;
        const std::size_t scene = one.pak.entries[one.pak.header->startup_scene].offset;
        const std::size_t record = scene + one.scene()->section[P2E_SEC_SKIN].offset;
        const std::size_t meshes = scene + one.scene()->section[P2E_SEC_MESH].offset;
        const auto head = [&](std::size_t field) { return blob + field; };
        CHECK(!refused(pak, record + offsetof(P2eSkinInstance, speed), 1.0f));
        CHECK(refused(pak, head(offsetof(P2eSkinHeader, magic)), 0u));
        CHECK(refused(pak, head(offsetof(P2eSkinHeader, version)), 9u));
        CHECK(refused(pak, head(offsetof(P2eSkinHeader, joint_count)), 33u));
        CHECK(refused(pak, head(offsetof(P2eSkinHeader, joint_count)), 0u));
        CHECK(refused(pak, head(offsetof(P2eSkinHeader, vertex_count)), 1005u)); // not the mesh's
        CHECK(refused(pak, head(offsetof(P2eSkinHeader, clip_count)), 17u));
        CHECK(refused(pak, head(offsetof(P2eSkinHeader, frame_count)), 1201u));
        CHECK(refused(pak, head(offsetof(P2eSkinHeader, frame_count)), 137u));
        for (std::size_t field : {offsetof(P2eSkinHeader, joint_offset), offsetof(P2eSkinHeader, vertex_offset),
                                  offsetof(P2eSkinHeader, clip_offset), offsetof(P2eSkinHeader, rotation_offset),
                                  offsetof(P2eSkinHeader, translation_offset)}) {
            CHECK(refused(pak, head(field), 0x7FFFFFF0u));
            CHECK(refused(pak, head(field), 68u)); // not aligned
        }
        CHECK(refused(pak, head(offsetof(P2eSkinHeader, radius)), -1.0f));
        CHECK(refused(pak, head(offsetof(P2eSkinHeader, center)), 0x7F800000u));
        const std::size_t joint = blob + skin->joint_offset + sizeof(P2eSkinJoint);
        CHECK(refused(pak, joint + offsetof(P2eSkinJoint, parent), 1)); // itself
        CHECK(refused(pak, joint + offsetof(P2eSkinJoint, parent), -2));
        CHECK(refused(pak, joint + offsetof(P2eSkinJoint, inverse_bind), 0x7FC00000u));
        const std::size_t vertex = blob + skin->vertex_offset + 40 * sizeof(P2eSkinVertex);
        CHECK(refused(pak, vertex + offsetof(P2eSkinVertex, joint), std::uint8_t{32}));
        CHECK(refused(pak, vertex + offsetof(P2eSkinVertex, joint) + 1, std::uint8_t{200}));
        CHECK(refused(pak, vertex + offsetof(P2eSkinVertex, weight), std::uint16_t{0x0000}));
        CHECK(refused(pak, vertex + offsetof(P2eSkinVertex, weight), std::uint16_t{0x8080}));
        const std::size_t clip = blob + skin->clip_offset + sizeof(P2eSkinClip);
        CHECK(refused(pak, clip + offsetof(P2eSkinClip, frame_count), 0u));
        CHECK(refused(pak, clip + offsetof(P2eSkinClip, frame_count), 4000u));
        CHECK(refused(pak, clip + offsetof(P2eSkinClip, first_frame), 0u));
        CHECK(refused(pak, clip + offsetof(P2eSkinClip, name), p2e_hash("idle")));
        CHECK(refused(pak, blob + skin->rotation_offset + 8 * 40, std::uint64_t{0})); // no rotation
        CHECK(refused(pak, blob + skin->translation_offset + 12 * 40, 0x7F800000u));
        CHECK(refused(pak, record + offsetof(P2eSkinInstance, entity), 77u));
        CHECK(refused(pak, record + offsetof(P2eSkinInstance, entity), 0u)); // the camera has no mesh
        CHECK(refused(pak, record + offsetof(P2eSkinInstance, skin), one.entry(P2E_ASSET_MESH)));
        CHECK(refused(pak, record + offsetof(P2eSkinInstance, skin), P2E_NONE));
        CHECK(refused(pak, record + offsetof(P2eSkinInstance, clip), 3u));
        CHECK(refused(pak, record + offsetof(P2eSkinInstance, flags), 8u));
        CHECK(refused(pak, record + offsetof(P2eSkinInstance, speed), -1.0f));
        CHECK(refused(pak, record + offsetof(P2eSkinInstance, speed), 0x7FC00000u));
        CHECK(refused(pak, scene + offsetof(P2eSceneHeader, section) + 8 * P2E_SEC_SKIN, 17u));
        CHECK(refused(pak, meshes + offsetof(P2eMeshInstance, mesh), entry));
        CHECK(refused(pak, offsetof(P2ePakHeader, required_modules),
                      one.pak.header->required_modules & ~P2E_MODULE_SKINNING));
        CHECK(refused(pak, offsetof(P2ePakHeader, required_modules),
                      static_cast<std::uint32_t>(P2E_MODULE_SKINNING))); // needs 3D
        CHECK(refused(pak, offsetof(P2ePakHeader, version), 9u));

        // The same checks reach a skin that arrives with its scene's group.
        const std::size_t resident = one.pak.header->resident_size;
        CHECK(blob >= resident);
        std::uint32_t offset = 0, size = 0;
        p2e_pak_scene_group(&one.pak, one.pak.header->startup_scene, &offset, &size);
        const auto load = [&](std::size_t at, std::uint32_t value) {
            std::vector<std::uint8_t> copy = pak;
            if (at) std::memcpy(copy.data() + at, &value, sizeof value);
            const auto head_ = aligned({copy.begin(), copy.begin() + static_cast<std::ptrdiff_t>(resident)});
            const auto group = aligned({copy.begin() + offset, copy.begin() + offset + size});
            P2ePak p{};
            if (p2e_pak_open(&p, head_.data(), resident) != P2E_OK) return P2E_ERR_FORMAT;
            return p2e_pak_load_group(&p, p.header->startup_scene, group.data());
        };
        CHECK(load(0, 0) == P2E_OK);
        CHECK(load(head(offsetof(P2eSkinHeader, joint_count)), 40) == P2E_ERR_LIMIT);
        CHECK(load(head(offsetof(P2eSkinHeader, vertex_count)), 1005) != P2E_OK); // checked against the mesh

        fuzz(pak, 3000);
    }
}
