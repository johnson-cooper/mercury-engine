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

#include "audio.hpp"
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

// 5x7 glyphs for ASCII 32..95, one byte per row, bit 4 on the left.
constexpr std::uint8_t kGlyphs[64][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00},
    {0x0A,0x1F,0x0A,0x0A,0x0A,0x1F,0x0A}, {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, {0x18,0x19,0x02,0x04,0x08,0x13,0x03},
    {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}, {0x04,0x04,0x00,0x00,0x00,0x00,0x00}, {0x02,0x04,0x08,0x08,0x08,0x04,0x02},
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, {0x00,0x04,0x04,0x1F,0x04,0x04,0x00},
    {0x00,0x00,0x00,0x00,0x0C,0x04,0x08}, {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C},
    {0x00,0x01,0x02,0x04,0x08,0x10,0x00}, {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00},
    {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00},
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, {0x0E,0x11,0x01,0x0D,0x15,0x15,0x0E},
    {0x0E,0x11,0x11,0x11,0x1F,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
    {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
    {0x11,0x11,0x11,0x0A,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E},
    {0x00,0x10,0x08,0x04,0x02,0x01,0x00}, {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, {0x04,0x0A,0x11,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F},
};

// 16 by 4 cells of 8x8, white glyphs with a one pixel drop shadow.
Image fontImage()
{
    Image im{128, 32, Bytes(128 * 32 * 4, 0)};
    for (int pass = 0; pass < 2; pass++) { // shadows first, so glyphs cover them
        for (int g = 0; g < 64; g++) {
            for (int y = 0; y < 7; y++) {
                for (int x = 0; x < 5; x++) {
                    if (!(kGlyphs[g][y] & (16 >> x))) continue;
                    const int px = g % 16 * 8 + x + 1 - pass, py = g / 16 * 8 + y + 1 - pass;
                    std::uint8_t* p = &im.rgba[(py * 128 + px) * 4];
                    p[0] = p[1] = p[2] = pass ? 255 : 16;
                    p[3] = 255;
                }
            }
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

namespace {

void range(float value, float lo, float hi, const std::string& what)
{
    if (!(value >= lo && value <= hi)) {
        char text[64];
        std::snprintf(text, sizeof text, " must be %g..%g.", lo, hi);
        fail(what + text);
    }
}

Bytes soundBlob(const std::string& file, bool loop)
{
    const Wave wave = parseWav(readFile(std::filesystem::path(file)));
    const std::vector<std::uint8_t> data = encodeAdpcm(wave.samples, loop);
    P2eSoundHeader h{};
    h.magic = P2E_SOUND_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.sample_rate = wave.rate;
    h.loop = loop ? 1 : 0;
    h.data_size = static_cast<std::uint32_t>(data.size());
    Bytes b(sizeof h, 0);
    h.data_offset = append(b, data.data(), data.size());
    put(b, 0, h);
    return b;
}

Bytes tilemapBlob(const Tilemap& map, const std::string& name)
{
    if (map.tileSize[0] < 8 || map.tileSize[0] > 128 || map.tileSize[1] < 8 || map.tileSize[1] > 128)
        fail(name + ": tiles must be 8..128 pixels.");
    if (map.columns < 1 || map.columns > 64 || map.rows < 1 || map.rows > 64) fail(name + ": tileset grid must be 1..64.");
    std::vector<std::uint16_t> cells;
    std::uint16_t highest = 1;
    for (int y = 0; y < map.height; y++) {
        for (int x = 0; x < map.width; x++) {
            cells.push_back(map.cell(x, y));
            highest = std::max(highest, cells.back());
        }
    }
    if (highest > map.columns * map.rows || highest > P2E_MAX_TILES) fail(name + ": a cell uses a tile the tileset does not have.");
    std::vector<std::uint8_t> flags = map.flags;
    flags.resize(highest, 0);
    P2eTilemapHeader h{};
    h.magic = P2E_TILEMAP_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.width = static_cast<std::uint32_t>(map.width);
    h.height = static_cast<std::uint32_t>(map.height);
    h.tile_width = static_cast<std::uint32_t>(map.tileSize[0]);
    h.tile_height = static_cast<std::uint32_t>(map.tileSize[1]);
    h.columns = static_cast<std::uint32_t>(map.columns);
    h.rows = static_cast<std::uint32_t>(map.rows);
    h.tile_count = highest;
    Bytes b(sizeof h, 0);
    h.cell_offset = append(b, cells.data(), cells.size());
    h.flag_offset = append(b, flags.data(), flags.size());
    put(b, 0, h);
    return b;
}

// Collects the assets and scenes reachable from the start scene into one PAK.
struct Cooker {
    const Project& project;
    CookCache* cache;
    CookResult result;
    std::vector<Bytes> blobs;
    std::vector<std::uint32_t> types;
    std::map<Id, std::uint32_t> entryOf;            // assets, keyed like the cache
    std::map<std::string, std::uint32_t> sceneOf;   // scene path to entry
    std::vector<std::pair<std::string, std::uint32_t>> pending;

    std::uint32_t add(std::uint32_t type, Id id, const std::string& name, Bytes blob)
    {
        const auto index = static_cast<std::uint32_t>(blobs.size());
        blobs.push_back(std::move(blob));
        types.push_back(type);
        result.assets.push_back({id, name, 0});
        return index;
    }

    std::uint32_t asset(Id id, AssetType type, const std::string& user, bool loop = false)
    {
        if (id == 0 && type != AssetType::Mesh) return P2E_NONE;
        const Asset* a = project.findAsset(id);
        const char* kind = type == AssetType::Mesh ? "mesh " : type == AssetType::Sound ? "sound " : "texture ";
        if (!a || a->type != type) fail(user + " references a missing " + kind + idToString(id) + ".");
        const Id key = loop ? ~id : id; // a sound used as music needs its own, looping copy
        if (const auto it = entryOf.find(key); it != entryOf.end()) return it->second;
        const std::string file = a->path.empty() ? std::string() : (project.root / a->path).string();
        Bytes blob;
        if (cache && cache->count(key)) blob = cache->at(key);
        else if (type == AssetType::Mesh) blob = meshBlob(id == kBuiltinCube ? cubeVertices() : objVertices(readFile(std::filesystem::path(file))));
        else if (type == AssetType::Sound) blob = soundBlob(file, loop);
        else if (id == kBuiltinChecker) blob = textureBlob(checkerImage());
        else if (id == kBuiltinBadge) blob = textureBlob(badgeImage());
        else if (id == kBuiltinFont) blob = textureBlob(fontImage());
        else blob = textureBlob(loadImage(file, a->name, result.warnings));
        if (cache) cache->emplace(key, blob);
        const std::uint32_t index = add(type == AssetType::Mesh ? P2E_ASSET_MESH : type == AssetType::Sound ? P2E_ASSET_SOUND : P2E_ASSET_TEXTURE,
                                        id, a->name, std::move(blob));
        entryOf[key] = index;
        return index;
    }

    std::uint32_t sceneEntry(const std::string& path, const std::string& user)
    {
        if (const auto it = sceneOf.find(path); it != sceneOf.end()) return it->second;
        if (!std::filesystem::exists(project.root / path)) fail(user + " leads to a missing scene: " + path);
        const std::uint32_t index = add(P2E_ASSET_SCENE, 0, path, {});
        sceneOf[path] = index;
        pending.emplace_back(path, index);
        return index;
    }

    Bytes scene(const Scene& source, std::vector<Id>* entityIds)
    {
        if (source.entities.size() > P2E_MAX_ENTITIES) fail("Too many entities.");
        std::vector<P2eEntity> entities;
        std::vector<P2eCamera> cameras;
        std::vector<P2eMeshInstance> meshes;
        std::vector<P2eSprite> sprites;
        std::vector<P2eSpin> spins;
        std::vector<P2eTilemap> maps;
        std::vector<P2eAnimator> animators;
        std::vector<P2ePlayer> players;
        std::vector<P2eTrigger> triggers;
        std::vector<P2eMover> movers;
        std::vector<P2eText> texts;
        std::vector<std::pair<int, std::uint32_t>> draw; // layer, item
        std::vector<P2eMat4> world;
        std::map<Id, std::uint32_t> indexOf;
        P2eSceneHeader h{};
        h.magic = P2E_SCENE_MAGIC;
        h.version = P2E_FORMAT_VERSION;
        h.camera_follow = -1;
        std::copy(source.clearColor.begin(), source.clearColor.end(), h.clear_color);

        for (const Entity* e : ordered(source)) {
            const auto index = static_cast<std::uint32_t>(entities.size());
            const std::string& name = e->name;
            const bool flat = e->is2D();
            indexOf[e->id] = index;
            if (entityIds) entityIds->push_back(e->id);

            const Entity* parent = e->parent ? source.find(e->parent) : nullptr;
            if (flat && (e->mesh || e->camera)) fail(name + " mixes 2D components with a mesh or 3D camera.");
            if (parent && parent->is2D() != flat && (flat ? parent->transform3d.has_value() : e->transform3d.has_value()))
                fail(name + " cannot be a child of " + parent->name + ": one is 2D and the other 3D.");

            P2eEntity out{};
            if (flat) {
                const Transform2D t = e->transform2d.value_or(Transform2D{});
                out.position[0] = t.position[0];
                out.position[1] = t.position[1];
                out.scale[0] = t.scale[0];
                out.scale[1] = t.scale[1];
                out.scale[2] = 1;
                quaternion({0, 0, t.rotation}, out.rotation);
            } else {
                const Transform3D t = e->transform3d.value_or(Transform3D{});
                std::copy(t.position.begin(), t.position.end(), out.position);
                std::copy(t.scale.begin(), t.scale.end(), out.scale);
                quaternion(t.rotation, out.rotation);
            }
            out.flags = e->enabled ? P2E_ENTITY_ENABLED : 0;
            out.parent = e->parent ? static_cast<std::int32_t>(indexOf.at(e->parent)) : -1;
            entities.push_back(out);
            P2eMat4 matrix;
            p2e_mat4_from_trs(&matrix, out.position, out.rotation, out.scale);
            if (out.parent >= 0) p2e_mat4_mul(&matrix, &world[out.parent], &matrix);
            world.push_back(matrix);

            if (e->camera) cameras.push_back({index, e->camera->fovY * kRadians, e->camera->nearZ, e->camera->farZ});
            if (e->mesh) {
                P2eMeshInstance m{};
                m.entity = index;
                m.mesh = asset(e->mesh->mesh, AssetType::Mesh, name);
                m.texture = asset(e->mesh->texture, AssetType::Texture, name);
                std::copy(e->mesh->color.begin(), e->mesh->color.end(), m.color);
                meshes.push_back(m);
            }
            if (e->animation && !e->sprite) fail(name + ": a sprite animation needs a sprite.");
            if (e->sprite) {
                P2eSprite s{};
                s.entity = index;
                s.texture = asset(e->sprite->texture, AssetType::Texture, name);
                range(e->sprite->size[0], 0, 4096, name + " sprite width");
                range(e->sprite->size[1], 0, 4096, name + " sprite height");
                s.size[0] = e->sprite->size[0];
                s.size[1] = e->sprite->size[1];
                s.uv[2] = s.uv[3] = 1;
                std::copy(e->sprite->color.begin(), e->sprite->color.end(), s.color);
                s.flags = e->sprite->screen ? P2E_SCREEN_SPACE : 0;
                s.animator = P2E_NONE;
                if (const auto& a = e->animation) {
                    P2eAnimator out2{};
                    range(static_cast<float>(a->columns), 1, 64, name + " animation columns");
                    range(static_cast<float>(a->rows), 1, 64, name + " animation rows");
                    range(a->fps, 0, 120, name + " animation fps");
                    out2.columns = static_cast<std::uint16_t>(a->columns);
                    out2.rows = static_cast<std::uint16_t>(a->rows);
                    out2.fps = a->fps;
                    for (int c = 0; c < P2E_CLIP_COUNT; c++) {
                        const int first = a->clips[c][0], count = a->clips[c][1];
                        if (first < 0 || count < 0 || first + count > a->columns * a->rows || (c == 0 && count < 1))
                            fail(name + ": animation clip frames fall outside the sheet, or the idle clip is empty.");
                        out2.first[c] = static_cast<std::uint16_t>(first);
                        out2.count[c] = static_cast<std::uint16_t>(count);
                    }
                    s.animator = static_cast<std::uint32_t>(animators.size());
                    animators.push_back(out2);
                }
                draw.emplace_back(e->sprite->layer, P2E_DRAW_ITEM(P2E_DRAW_SPRITE, sprites.size()));
                sprites.push_back(s);
            }
            if (e->spin) {
                P2eSpin s{};
                s.entity = index;
                for (int i = 0; i < 3; i++) s.radians_per_second[i] = e->spin->degreesPerSecond[i] * kRadians;
                spins.push_back(s);
            }
            if (const auto& m = e->tilemap) {
                if (maps.size() >= P2E_MAX_TILEMAPS) fail("A scene can hold at most 8 tilemaps.");
                P2eTilemap t{};
                t.entity = index;
                t.tilemap = add(P2E_ASSET_TILEMAP, e->id, name + " (tilemap)", tilemapBlob(*m, name));
                t.texture = asset(m->tileset, AssetType::Texture, name);
                if (t.texture == P2E_NONE) fail(name + ": a tilemap needs a tileset texture.");
                std::copy(m->color.begin(), m->color.end(), t.color);
                draw.emplace_back(m->layer, P2E_DRAW_ITEM(P2E_DRAW_TILEMAP, maps.size()));
                maps.push_back(t);
            }
            if (const auto& v = e->text) {
                P2eText t{};
                t.entity = index;
                t.texture = asset(kBuiltinFont, AssetType::Texture, name);
                t.flags = v->world ? 0 : P2E_SCREEN_SPACE;
                range(v->size, 1, 128, name + " text size");
                t.glyph_size = v->size;
                std::copy(v->color.begin(), v->color.end(), t.color);
                if (v->text.size() >= P2E_TEXT_CAPACITY) result.warnings.push_back(name + ": text cut to 31 characters.");
                v->text.copy(t.text, P2E_TEXT_CAPACITY - 1);
                draw.emplace_back(v->layer, P2E_DRAW_ITEM(P2E_DRAW_TEXT, texts.size()));
                texts.push_back(t);
            }
            if (const auto& v = e->player) {
                if (!players.empty()) fail("A scene can have only one player.");
                if (e->parent) fail(name + ": the player cannot have a parent.");
                range(v->halfSize[0], 1, 256, name + " player half width");
                range(v->halfSize[1], 1, 256, name + " player half height");
                range(v->moveSpeed, 0, 2000, name + " move speed");
                range(v->jumpSpeed, 0, 2000, name + " jump speed");
                range(v->gravity, 0, 20000, name + " gravity");
                range(v->maxFall, 0, 2000, name + " fall speed");
                P2ePlayer p{};
                p.entity = index;
                p.flags = v->topDown ? P2E_PLAYER_TOPDOWN : 0;
                p.half_width = v->halfSize[0];
                p.half_height = v->halfSize[1];
                p.move_speed = v->moveSpeed;
                p.jump_speed = v->jumpSpeed;
                p.gravity = v->gravity;
                p.max_fall = v->maxFall;
                p.jump_sound = asset(v->jumpSound, AssetType::Sound, name);
                p.hurt_sound = asset(v->hurtSound, AssetType::Sound, name);
                players.push_back(p);
            }
            if (const auto& v = e->trigger) {
                range(v->halfSize[0], 0, 4096, name + " trigger half width");
                range(v->halfSize[1], 0, 4096, name + " trigger half height");
                P2eTrigger t{};
                t.entity = index;
                t.kind = static_cast<std::uint32_t>(v->kind);
                t.half_width = v->halfSize[0];
                t.half_height = v->halfSize[1];
                t.target_scene = v->kind == TriggerKind::Goal && !v->scene.empty() ? sceneEntry(v->scene, name) : P2E_NONE;
                t.sound = asset(v->sound, AssetType::Sound, name);
                triggers.push_back(t);
            }
            if (const auto& v = e->mover) {
                if (!flat || e->player) fail(name + ": a mover applies to 2D entities other than the player.");
                range(v->period, 0.1f, 3600, name + " mover period");
                movers.push_back({index, {v->offset[0], v->offset[1]}, v->period});
            }
            if (e->cameraFollow) {
                if (h.camera_follow >= 0) fail("Only one entity can be followed by the camera.");
                h.camera_follow = static_cast<std::int32_t>(index);
            }
        }

        // The level edges are those of its tilemaps: they bound the camera and the player.
        bool bounded = false;
        for (const auto& m : maps) {
            const auto* t = reinterpret_cast<const P2eTilemapHeader*>(blobs[m.tilemap].data());
            const float left = world[m.entity].m[12], top = world[m.entity].m[13];
            const float right = left + static_cast<float>(t->width * t->tile_width);
            const float bottom = top + static_cast<float>(t->height * t->tile_height);
            h.camera_bounds[0] = bounded ? std::min(h.camera_bounds[0], left) : left;
            h.camera_bounds[1] = bounded ? std::min(h.camera_bounds[1], top) : top;
            h.camera_bounds[2] = bounded ? std::max(h.camera_bounds[2], right) : right;
            h.camera_bounds[3] = bounded ? std::max(h.camera_bounds[3], bottom) : bottom;
            bounded = true;
        }
        h.music = asset(source.music, AssetType::Sound, source.name + " music", true);
        if (!meshes.empty() && cameras.empty()) result.warnings.push_back(source.name + ": no camera, so meshes will not be drawn.");

        std::stable_sort(draw.begin(), draw.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<std::uint32_t> items;
        for (const auto& d : draw) items.push_back(d.second);

        Bytes b(sizeof h, 0);
        const auto section = [&](int which, const auto& records) {
            h.section[which].count = static_cast<std::uint32_t>(records.size());
            h.section[which].offset = append(b, records.data(), records.size());
        };
        section(P2E_SEC_ENTITY, entities);
        section(P2E_SEC_CAMERA, cameras);
        section(P2E_SEC_MESH, meshes);
        section(P2E_SEC_SPRITE, sprites);
        section(P2E_SEC_SPIN, spins);
        section(P2E_SEC_TILEMAP, maps);
        section(P2E_SEC_ANIMATOR, animators);
        section(P2E_SEC_PLAYER, players);
        section(P2E_SEC_TRIGGER, triggers);
        section(P2E_SEC_MOVER, movers);
        section(P2E_SEC_TEXT, texts);
        section(P2E_SEC_DRAW, items);
        put(b, 0, h);
        return b;
    }
};

} // namespace

CookResult cook(const Project& project, const Scene& scene, CookCache* cache, const std::string& scenePath)
{
    Cooker c{project, cache};
    const std::string startPath = scenePath.empty() ? project.startupScene : scenePath;
    c.add(P2E_ASSET_SCENE, 0, scene.name, {});
    c.sceneOf[startPath] = 0;
    c.blobs[0] = c.scene(scene, &c.result.entities);
    // Scenes reached from triggers, each cooked once.
    for (std::size_t i = 0; i < c.pending.size(); i++) {
        const auto [path, index] = c.pending[i];
        Bytes blob = c.scene(loadScene(project, path), nullptr);
        c.blobs[index] = std::move(blob);
    }

    CookResult& result = c.result;
    std::size_t soundBytes = 0;
    for (std::size_t i = 0; i < c.blobs.size(); i++) {
        if (c.types[i] == P2E_ASSET_TEXTURE) {
            const auto* t = reinterpret_cast<const P2eTextureHeader*>(c.blobs[i].data());
            result.textureBytes += P2E_CT32_TEXTURE_BYTES(t->width, t->height);
        } else if (c.types[i] == P2E_ASSET_SOUND) {
            soundBytes += reinterpret_cast<const P2eSoundHeader*>(c.blobs[i].data())->data_size;
        }
    }
    result.soundBytes = soundBytes;
    if (result.textureBytes > P2E_GS_TEXTURE_BYTES)
        result.blockers.push_back("Textures need " + std::to_string(result.textureBytes / 1024) + " KiB, more than the " +
                                  std::to_string(P2E_GS_TEXTURE_BYTES / 1024) + " KiB of GS memory left beside the frame buffers.");
    if (soundBytes > P2E_SPU_SAMPLE_BYTES)
        result.blockers.push_back("Sounds need " + std::to_string(soundBytes / 1024) + " KiB, more than the " +
                                  std::to_string(P2E_SPU_SAMPLE_BYTES / 1024) + " KiB of SPU2 memory available.");

    if (c.blobs.size() > P2E_MAX_ASSETS) fail("Too many assets in one PAK.");
    std::vector<P2ePakEntry> entries(c.blobs.size());
    Bytes pak(sizeof(P2ePakHeader), 0);
    const std::uint32_t entryOffset = append(pak, entries.data(), entries.size());
    for (std::size_t i = 0; i < c.blobs.size(); i++) {
        entries[i].asset_id = result.assets[i].id;
        entries[i].type = c.types[i];
        entries[i].offset = append(pak, c.blobs[i].data(), c.blobs[i].size());
        entries[i].size = static_cast<std::uint32_t>(c.blobs[i].size());
        result.assets[i].bytes = c.blobs[i].size();
    }
    align(pak);
    std::memcpy(pak.data() + entryOffset, entries.data(), entries.size() * sizeof(P2ePakEntry));
    P2ePakHeader ph{};
    ph.magic = P2E_PAK_MAGIC;
    ph.version = P2E_FORMAT_VERSION;
    ph.asset_count = static_cast<std::uint32_t>(c.blobs.size());
    ph.total_size = static_cast<std::uint32_t>(pak.size());
    ph.entry_offset = entryOffset;
    ph.startup_scene = 0;
    put(pak, 0, ph);
    if (pak.size() > P2E_MAX_PAK_BYTES)
        result.blockers.push_back("GAME.PAK is " + std::to_string((pak.size() + 1023) / 1024) + " KiB, more than the " +
                                  std::to_string(P2E_MAX_PAK_BYTES / 1024) + " KiB the PS2 runtime can load.");
    result.pak = std::move(pak);
    return std::move(result);
}

} // namespace p2e
