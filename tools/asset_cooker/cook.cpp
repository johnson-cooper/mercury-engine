#include "cook.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <sstream>
#include <stdexcept>

#include <stb_image.h>

#include "p2e/runtime.h"

namespace p2e {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kRadians = kPi / 180.0f;
using Bytes = std::vector<std::uint8_t>;

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

void align(Bytes& b) { b.resize((b.size() + P2E_ALIGN - 1) & ~std::size_t(P2E_ALIGN - 1), 0); }

template <class T> std::uint32_t append(Bytes& b, const T* items, std::size_t count)
{
    align(b);
    const auto offset = static_cast<std::uint32_t>(b.size());
    const auto* p = reinterpret_cast<const std::uint8_t*>(items);
    b.insert(b.end(), p, p + count * sizeof(T));
    return offset;
}

template <class T> void put(Bytes& b, std::size_t at, const T& value) { std::memcpy(b.data() + at, &value, sizeof value); }

struct Vertex {
    float position[4];
    float uv[4];
    float normal[4];
};

Bytes meshBlob(const std::vector<Vertex>& vertices)
{
    if (vertices.empty()) fail("Mesh has no triangles.");
    if (vertices.size() > P2E_MAX_MESH_VERTICES) fail("Mesh exceeds " + std::to_string(P2E_MAX_MESH_VERTICES) + " vertices.");
    std::vector<float> positions, uvs, normals;
    float lo[3] = {INFINITY, INFINITY, INFINITY}, hi[3] = {-INFINITY, -INFINITY, -INFINITY};
    for (const auto& v : vertices) {
        positions.insert(positions.end(), v.position, v.position + 4);
        uvs.insert(uvs.end(), v.uv, v.uv + 4);
        normals.insert(normals.end(), v.normal, v.normal + 4);
        for (int i = 0; i < 3; i++) {
            lo[i] = std::min(lo[i], v.position[i]);
            hi[i] = std::max(hi[i], v.position[i]);
        }
    }
    P2eMeshHeader h{};
    h.magic = P2E_MESH_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.vertex_count = static_cast<std::uint32_t>(vertices.size());
    h.batch_vertex_count = P2E_MAX_BATCH_VERTICES;
    for (int i = 0; i < 3; i++) h.bounds_center[i] = (lo[i] + hi[i]) * 0.5f;
    for (const auto& v : vertices) {
        float d = 0;
        for (int i = 0; i < 3; i++) d += (v.position[i] - h.bounds_center[i]) * (v.position[i] - h.bounds_center[i]);
        h.bounds_radius = std::max(h.bounds_radius, std::sqrt(d));
    }
    Bytes b(sizeof h, 0);
    h.position_offset = append(b, positions.data(), positions.size());
    h.uv_offset = append(b, uvs.data(), uvs.size());
    h.normal_offset = append(b, normals.data(), normals.size());
    put(b, 0, h);
    return b;
}

std::vector<Vertex> cubeVertices()
{
    // Per face: normal, then the right and up axes of that face.
    static const float faces[6][3][3] = {
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},   {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}, {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
        {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},  {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},  {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
    };
    static const float corners[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    std::vector<Vertex> out;
    for (const auto& f : faces) {
        for (const auto& c : corners) {
            Vertex v{};
            for (int i = 0; i < 3; i++) {
                v.position[i] = 0.5f * (f[0][i] + c[0] * f[1][i] + c[1] * f[2][i]);
                v.normal[i] = f[0][i];
            }
            v.position[3] = 1;
            v.uv[0] = (c[0] + 1) * 0.5f;
            v.uv[1] = (1 - c[1]) * 0.5f;
            v.uv[2] = 1;
            out.push_back(v);
        }
    }
    return out;
}

// Minimal Wavefront OBJ: v, vt, vn and polygonal f. Materials are ignored.
std::vector<Vertex> objVertices(const std::string& text)
{
    std::vector<std::array<float, 3>> positions, normals;
    std::vector<std::array<float, 2>> uvs;
    std::vector<Vertex> out;
    std::istringstream in(text);
    std::string line;
    int number = 0;
    const auto resolve = [&](const std::string& s, std::size_t count) -> std::size_t {
        const long i = std::strtol(s.c_str(), nullptr, 10);
        const long at = i < 0 ? static_cast<long>(count) + i : i - 1;
        if (i == 0 || at < 0 || at >= static_cast<long>(count)) fail("OBJ line " + std::to_string(number) + ": bad index.");
        return static_cast<std::size_t>(at);
    };
    while (std::getline(in, line)) {
        number++;
        std::istringstream ls(line);
        std::string tag;
        ls >> tag;
        if (tag == "v" || tag == "vn") {
            std::array<float, 3> v{};
            if (!(ls >> v[0] >> v[1] >> v[2]) || !std::isfinite(v[0] + v[1] + v[2])) fail("OBJ line " + std::to_string(number) + ": bad vector.");
            (tag == "v" ? positions : normals).push_back(v);
        } else if (tag == "vt") {
            std::array<float, 2> t{};
            if (!(ls >> t[0])) fail("OBJ line " + std::to_string(number) + ": bad texcoord.");
            ls >> t[1];
            uvs.push_back(t);
        } else if (tag == "f") {
            std::vector<Vertex> corners;
            std::string token;
            while (ls >> token) {
                std::string part[3];
                std::size_t k = 0;
                for (char c : token) {
                    if (c == '/') {
                        if (++k > 2) break;
                    } else {
                        part[k] += c;
                    }
                }
                Vertex v{};
                const auto& p = positions.at(resolve(part[0], positions.size()));
                std::copy(p.begin(), p.end(), v.position);
                v.position[3] = 1;
                v.uv[2] = 1;
                if (!part[1].empty()) {
                    const auto& t = uvs.at(resolve(part[1], uvs.size()));
                    v.uv[0] = t[0];
                    v.uv[1] = 1.0f - t[1]; // OBJ is bottom-left, cooked data is top-left
                }
                if (!part[2].empty()) {
                    const auto& n = normals.at(resolve(part[2], normals.size()));
                    std::copy(n.begin(), n.end(), v.normal);
                }
                corners.push_back(v);
            }
            if (corners.size() < 3) fail("OBJ line " + std::to_string(number) + ": face needs 3 corners.");
            for (std::size_t i = 2; i < corners.size(); i++) {
                out.push_back(corners[0]);
                out.push_back(corners[i - 1]);
                out.push_back(corners[i]);
                if (out.size() > P2E_MAX_MESH_VERTICES) fail("Mesh exceeds the vertex limit.");
            }
        }
    }
    return out;
}

struct Image {
    int width = 0, height = 0;
    Bytes rgba; // alpha 0..255
};

Image checkerImage()
{
    Image im{64, 64, Bytes(64 * 64 * 4)};
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 64; x++) {
            const bool light = ((x / 8) + (y / 8)) % 2 == 0;
            std::uint8_t* p = &im.rgba[(y * 64 + x) * 4];
            p[0] = light ? 235 : 60;
            p[1] = light ? 190 : 90;
            p[2] = light ? 80 : 160;
            p[3] = 255;
        }
    }
    return im;
}

Image badgeImage()
{
    Image im{32, 32, Bytes(32 * 32 * 4, 0)};
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            const float dx = x - 15.5f, dy = y - 15.5f, d = std::sqrt(dx * dx + dy * dy);
            if (d > 15.5f) continue;
            std::uint8_t* p = &im.rgba[(y * 32 + x) * 4];
            const bool ring = d > 11.0f;
            const bool notch = std::abs(dx) < 2.5f && dy < 0; // shows orientation
            p[0] = ring || notch ? 250 : 40;
            p[1] = ring || notch ? 250 : 200;
            p[2] = ring || notch ? 250 : 150;
            p[3] = 255;
        }
    }
    return im;
}

int powerOfTwo(int v)
{
    int p = 8;
    while (p < v && p < static_cast<int>(P2E_MAX_TEXTURE_SIZE)) p *= 2;
    return p;
}

Image loadImage(const std::string& file, const std::string& name, std::vector<std::string>& warnings)
{
    const std::string bytes = readFile(std::filesystem::path(file));
    int w = 0, h = 0, n = 0;
    const auto* data = reinterpret_cast<const stbi_uc*>(bytes.data());
    if (!stbi_info_from_memory(data, static_cast<int>(bytes.size()), &w, &h, &n)) fail(name + ": not a supported image.");
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) fail(name + ": image must be at most 4096x4096.");
    stbi_uc* px = stbi_load_from_memory(data, static_cast<int>(bytes.size()), &w, &h, &n, 4);
    if (!px) fail(name + ": " + stbi_failure_reason());
    Image out{powerOfTwo(w), powerOfTwo(h), {}};
    out.rgba.resize(static_cast<std::size_t>(out.width) * out.height * 4);
    // Box filter over each destination texel's source area (nearest when enlarging).
    for (int y = 0; y < out.height; y++) {
        const int y0 = y * h / out.height, y1 = std::max(y0 + 1, (y + 1) * h / out.height);
        for (int x = 0; x < out.width; x++) {
            const int x0 = x * w / out.width, x1 = std::max(x0 + 1, (x + 1) * w / out.width);
            unsigned sum[4] = {0, 0, 0, 0}, count = 0;
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1; sx++, count++)
                    for (int c = 0; c < 4; c++) sum[c] += px[(static_cast<std::size_t>(sy) * w + sx) * 4 + c];
            for (int c = 0; c < 4; c++) out.rgba[(static_cast<std::size_t>(y) * out.width + x) * 4 + c] = static_cast<std::uint8_t>((sum[c] + count / 2) / count);
        }
    }
    stbi_image_free(px);
    if (out.width != w || out.height != h)
        warnings.push_back(name + ": resized " + std::to_string(w) + "x" + std::to_string(h) + " to " + std::to_string(out.width) + "x" + std::to_string(out.height) + ".");
    return out;
}

Bytes textureBlob(Image im)
{
    for (std::size_t i = 3; i < im.rgba.size(); i += 4) im.rgba[i] = static_cast<std::uint8_t>((im.rgba[i] * 128 + 127) / 255);
    P2eTextureHeader h{};
    h.magic = P2E_TEXTURE_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.width = static_cast<std::uint32_t>(im.width);
    h.height = static_cast<std::uint32_t>(im.height);
    h.psm = P2E_PSMCT32;
    h.pixel_size = static_cast<std::uint32_t>(im.rgba.size());
    Bytes b(sizeof h, 0);
    h.pixel_offset = append(b, im.rgba.data(), im.rgba.size());
    put(b, 0, h);
    return b;
}

// q = qz * qy * qx, so X is applied first.
void quaternion(const std::array<float, 3>& degrees, float q[4])
{
    const float x = degrees[0] * kRadians * 0.5f, y = degrees[1] * kRadians * 0.5f, z = degrees[2] * kRadians * 0.5f;
    const float cx = std::cos(x), sx = std::sin(x), cy = std::cos(y), sy = std::sin(y), cz = std::cos(z), sz = std::sin(z);
    q[0] = sx * cy * cz - cx * sy * sz;
    q[1] = cx * sy * cz + sx * cy * sz;
    q[2] = cx * cy * sz - sx * sy * cz;
    q[3] = cx * cy * cz + sx * sy * sz;
}

// Parents before children; rejects cycles and dangling parents.
std::vector<const Entity*> ordered(const Scene& scene)
{
    std::vector<const Entity*> out;
    std::map<Id, int> state; // 1 = visiting, 2 = done
    const std::function<void(const Entity&)> visit = [&](const Entity& e) {
        if (state[e.id] == 2) return;
        if (state[e.id] == 1) fail("Entity hierarchy has a cycle at " + e.name + ".");
        state[e.id] = 1;
        if (e.parent) {
            const Entity* p = scene.find(e.parent);
            if (!p) fail(e.name + " has a missing parent.");
            visit(*p);
        }
        state[e.id] = 2;
        out.push_back(&e);
    };
    for (const auto& e : scene.entities) visit(e);
    return out;
}

} // namespace

CookResult cook(const Project& project, const Scene& scene, CookCache* cache)
{
    if (scene.entities.size() > P2E_MAX_ENTITIES) fail("Too many entities.");
    CookResult result;
    std::vector<Bytes> blobs(1); // entry 0 is the scene
    std::vector<std::uint32_t> types{P2E_ASSET_SCENE};
    result.assets.push_back({0, scene.name, 0});
    std::map<Id, std::uint32_t> entryOf;

    const auto reference = [&](Id id, AssetType type, const std::string& user) -> std::uint32_t {
        if (id == 0 && type == AssetType::Texture) return P2E_NONE;
        const Asset* a = project.findAsset(id);
        if (!a || a->type != type) fail(user + " references a missing " + (type == AssetType::Mesh ? "mesh " : "texture ") + idToString(id) + ".");
        if (const auto it = entryOf.find(id); it != entryOf.end()) return it->second;
        const std::string file = a->path.empty() ? std::string() : (project.root / a->path).string();
        Bytes blob;
        if (cache && cache->count(id)) blob = cache->at(id);
        else if (type == AssetType::Mesh) blob = meshBlob(id == kBuiltinCube ? cubeVertices() : objVertices(readFile(std::filesystem::path(file))));
        else if (id == kBuiltinChecker) blob = textureBlob(checkerImage());
        else if (id == kBuiltinBadge) blob = textureBlob(badgeImage());
        else blob = textureBlob(loadImage(file, a->name, result.warnings));
        if (cache) cache->emplace(id, blob);
        const auto index = static_cast<std::uint32_t>(blobs.size());
        blobs.push_back(std::move(blob));
        types.push_back(type == AssetType::Mesh ? P2E_ASSET_MESH : P2E_ASSET_TEXTURE);
        result.assets.push_back({id, a->name, 0});
        entryOf[id] = index;
        return index;
    };

    std::vector<P2eEntity> entities;
    std::vector<P2eCamera> cameras;
    std::vector<P2eMeshInstance> meshes;
    std::vector<std::pair<int, P2eSprite>> sprites;
    std::vector<P2eSpin> spins;
    std::map<Id, std::uint32_t> indexOf;
    struct Flat { float x = 0, y = 0, rotation = 0, sx = 1, sy = 1; };
    std::vector<Flat> flat; // accumulated 2D transform per entity

    for (const Entity* e : ordered(scene)) {
        const auto index = static_cast<std::uint32_t>(entities.size());
        indexOf[e->id] = index;
        result.entities.push_back(e->id);
        P2eEntity out{};
        const Transform3D t = e->transform3d.value_or(Transform3D{});
        std::copy(t.position.begin(), t.position.end(), out.position);
        std::copy(t.scale.begin(), t.scale.end(), out.scale);
        quaternion(t.rotation, out.rotation);
        out.flags = e->enabled ? P2E_ENTITY_ENABLED : 0;
        out.parent = e->parent ? static_cast<std::int32_t>(indexOf.at(e->parent)) : -1;
        entities.push_back(out);

        const Flat p = e->parent ? flat[indexOf.at(e->parent)] : Flat{};
        const Transform2D l = e->transform2d.value_or(Transform2D{});
        const float c = std::cos(p.rotation), s = std::sin(p.rotation);
        const float lx = l.position[0] * p.sx, ly = l.position[1] * p.sy;
        const Flat w{p.x + c * lx - s * ly, p.y + s * lx + c * ly, p.rotation + l.rotation * kRadians, p.sx * l.scale[0], p.sy * l.scale[1]};
        flat.push_back(w);

        if (e->camera) cameras.push_back({index, e->camera->fovY * kRadians, e->camera->nearZ, e->camera->farZ});
        if (e->mesh) {
            P2eMeshInstance m{};
            m.entity = index;
            m.mesh = reference(e->mesh->mesh, AssetType::Mesh, e->name);
            m.texture = reference(e->mesh->texture, AssetType::Texture, e->name);
            std::copy(e->mesh->color.begin(), e->mesh->color.end(), m.color);
            meshes.push_back(m);
        }
        if (e->sprite) {
            P2eSprite sp{};
            sp.entity = index;
            sp.texture = reference(e->sprite->texture, AssetType::Texture, e->name);
            sp.center[0] = w.x;
            sp.center[1] = w.y;
            sp.size[0] = e->sprite->size[0] * w.sx;
            sp.size[1] = e->sprite->size[1] * w.sy;
            sp.rotation = w.rotation;
            sp.uv[2] = sp.uv[3] = 1;
            std::copy(e->sprite->color.begin(), e->sprite->color.end(), sp.color);
            sprites.emplace_back(e->sprite->layer, sp);
        }
        if (e->spin) {
            P2eSpin sp{};
            sp.entity = index;
            for (int i = 0; i < 3; i++) sp.radians_per_second[i] = e->spin->degreesPerSecond[i] * kRadians;
            spins.push_back(sp);
        }
    }
    for (std::size_t i = 0; i < blobs.size(); i++)
        if (types[i] == P2E_ASSET_TEXTURE) {
            const auto* t = reinterpret_cast<const P2eTextureHeader*>(blobs[i].data());
            result.textureBytes += P2E_CT32_TEXTURE_BYTES(t->width, t->height);
        }
    if (result.textureBytes > P2E_GS_TEXTURE_BYTES)
        result.blockers.push_back("Textures need " + std::to_string(result.textureBytes / 1024) + " KiB, more than the " +
                                  std::to_string(P2E_GS_TEXTURE_BYTES / 1024) + " KiB of GS memory left beside the frame buffers.");
    if (!meshes.empty() && cameras.empty()) result.warnings.push_back("No camera: meshes will not be drawn.");
    std::stable_sort(sprites.begin(), sprites.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<P2eSprite> sortedSprites;
    for (const auto& s : sprites) sortedSprites.push_back(s.second);

    P2eSceneHeader h{};
    h.magic = P2E_SCENE_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.entity_count = static_cast<std::uint32_t>(entities.size());
    h.camera_count = static_cast<std::uint32_t>(cameras.size());
    h.mesh_count = static_cast<std::uint32_t>(meshes.size());
    h.sprite_count = static_cast<std::uint32_t>(sortedSprites.size());
    h.spin_count = static_cast<std::uint32_t>(spins.size());
    std::copy(scene.clearColor.begin(), scene.clearColor.end(), h.clear_color);
    Bytes sb(sizeof h, 0);
    h.entity_offset = append(sb, entities.data(), entities.size());
    h.camera_offset = append(sb, cameras.data(), cameras.size());
    h.mesh_offset = append(sb, meshes.data(), meshes.size());
    h.sprite_offset = append(sb, sortedSprites.data(), sortedSprites.size());
    h.spin_offset = append(sb, spins.data(), spins.size());
    put(sb, 0, h);
    blobs[0] = std::move(sb);

    std::vector<P2ePakEntry> entries(blobs.size());
    Bytes pak(sizeof(P2ePakHeader), 0);
    const std::uint32_t entryOffset = append(pak, entries.data(), entries.size());
    for (std::size_t i = 0; i < blobs.size(); i++) {
        entries[i].asset_id = result.assets[i].id;
        entries[i].type = types[i];
        entries[i].offset = append(pak, blobs[i].data(), blobs[i].size());
        entries[i].size = static_cast<std::uint32_t>(blobs[i].size());
        result.assets[i].bytes = blobs[i].size();
    }
    align(pak);
    std::memcpy(pak.data() + entryOffset, entries.data(), entries.size() * sizeof(P2ePakEntry));
    P2ePakHeader ph{};
    ph.magic = P2E_PAK_MAGIC;
    ph.version = P2E_FORMAT_VERSION;
    ph.asset_count = static_cast<std::uint32_t>(blobs.size());
    ph.total_size = static_cast<std::uint32_t>(pak.size());
    ph.entry_offset = entryOffset;
    ph.startup_scene = 0;
    put(pak, 0, ph);
    if (pak.size() > P2E_MAX_PAK_BYTES)
        result.blockers.push_back("GAME.PAK is " + std::to_string((pak.size() + 1023) / 1024) + " KiB, more than the " +
                                  std::to_string(P2E_MAX_PAK_BYTES / 1024) + " KiB the PS2 runtime can load.");
    result.pak = std::move(pak);
    return result;
}

} // namespace p2e
