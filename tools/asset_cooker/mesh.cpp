#include "mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

#include <stb_image.h>

#include "gltf.hpp"
#include "project.hpp"

namespace fs = std::filesystem;

namespace p2e {
namespace {

using Vec = std::array<float, 3>;

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error(message); }

Vec operator-(const Vec& a, const Vec& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
float dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec cross(const Vec& a, const Vec& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
Vec normalized(const Vec& v)
{
    const float length = std::sqrt(dot(v, v));
    return length > 1e-12f ? Vec{v[0] / length, v[1] / length, v[2] / length} : Vec{0, 1, 0};
}
Vec point(const float* m, const Vec& p)
{
    return {m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12], m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
            m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]};
}
// Normals follow the cofactor matrix, which stays right under non-uniform scale.
Vec direction(const float* m, const Vec& n)
{
    const Vec x{m[0], m[1], m[2]}, y{m[4], m[5], m[6]}, z{m[8], m[9], m[10]};
    const Vec a = cross(y, z), b = cross(z, x), c = cross(x, y);
    const float sign = dot(x, a) < 0 ? -1.0f : 1.0f;
    return normalized({(a[0] * n[0] + b[0] * n[1] + c[0] * n[2]) * sign, (a[1] * n[0] + b[1] * n[1] + c[1] * n[2]) * sign,
                       (a[2] * n[0] + b[2] * n[1] + c[2] * n[2]) * sign});
}

void checkCount(std::size_t vertices)
{
    if (vertices > P2E_MAX_MESH_VERTICES) fail("Mesh exceeds " + std::to_string(P2E_MAX_MESH_VERTICES) + " vertices.");
}

// Corners without a normal take the face's.
void fillNormals(std::vector<Vertex>& v, std::size_t from)
{
    for (std::size_t i = from; i + 2 < v.size(); i += 3) {
        const Vec face = normalized(cross(v[i + 1].position - v[i].position, v[i + 2].position - v[i].position));
        for (std::size_t k = i; k < i + 3; k++)
            if (dot(v[k].normal, v[k].normal) == 0) v[k].normal = face;
    }
}

// Minimal Wavefront OBJ: v, vt, vn and polygonal f. Materials are ignored.
std::vector<Vertex> objVertices(const std::string& text)
{
    std::vector<Vec> positions, normals;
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
            Vec v{};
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
                Vertex v;
                v.position = positions.at(resolve(part[0], positions.size()));
                if (!part[1].empty()) {
                    const auto& t = uvs.at(resolve(part[1], uvs.size()));
                    v.uv = {t[0], 1.0f - t[1]}; // OBJ is bottom-left, cooked data is top-left
                }
                if (!part[2].empty()) v.normal = normals.at(resolve(part[2], normals.size()));
                corners.push_back(v);
            }
            if (corners.size() < 3) fail("OBJ line " + std::to_string(number) + ": face needs 3 corners.");
            for (std::size_t i = 2; i < corners.size(); i++) {
                out.insert(out.end(), {corners[0], corners[i - 1], corners[i]});
                checkCount(out.size());
            }
        }
    }
    fillNormals(out, 0);
    return out;
}

// A URI that names a file beside the model: nothing absolute, nothing upward.
fs::path localUri(const char* uri)
{
    std::string decoded = uri;
    decoded.resize(cgltf_decode_uri(decoded.data()));
    if (decoded.empty() || decoded.find(':') != std::string::npos || decoded.find("..") != std::string::npos ||
        fs::path(decoded).has_root_path())
        fail("glTF refers outside its folder: " + decoded);
    return fs::path(decoded);
}

bool isData(const char* uri) { return uri && std::string(uri).rfind("data:", 0) == 0; }

std::uint8_t srgb(float linear)
{
    return static_cast<std::uint8_t>(std::lround(std::pow(std::clamp(linear, 0.0f, 1.0f), 1.0f / 2.2f) * 255.0f));
}

struct Dropped {
    std::size_t count = 0;
    float most = 0;
};

// The two largest influences of a corner, renormalized to bytes that sum to
// 255. The joint numbers are the skin's own.
void skinWeights(const cgltf_primitive& primitive, const cgltf_skin& skin, std::size_t index, Vertex& v, const std::string& name,
                 Dropped& dropped)
{
    std::vector<std::pair<unsigned, float>> found; // joint, weight
    float total = 0;
    for (std::size_t a = 0; a < primitive.attributes_count; a++) {
        const cgltf_attribute& at = primitive.attributes[a];
        if (at.type != cgltf_attribute_type_joints) continue;
        const cgltf_accessor* weights = nullptr;
        for (std::size_t b = 0; b < primitive.attributes_count; b++)
            if (primitive.attributes[b].type == cgltf_attribute_type_weights && primitive.attributes[b].index == at.index)
                weights = primitive.attributes[b].data;
        cgltf_uint joints[4] = {};
        float values[4] = {};
        if (!weights || !cgltf_accessor_read_uint(at.data, index, joints, 4) || !cgltf_accessor_read_float(weights, index, values, 4))
            fail(name + ": the glTF joints and weights do not match.");
        for (int k = 0; k < 4; k++) {
            if (!(values[k] >= 0 && values[k] <= 1.001f)) fail(name + ": a glTF skin weight is out of range.");
            if (values[k] == 0) continue;
            if (joints[k] >= skin.joints_count) fail(name + ": a glTF joint index is out of range.");
            total += values[k];
            const auto same = std::find_if(found.begin(), found.end(), [&](const auto& f) { return f.first == joints[k]; });
            if (same != found.end()) same->second += values[k];
            else found.emplace_back(joints[k], values[k]);
        }
    }
    if (!(total > 0)) fail(name + ": a vertex of the skinned mesh has no joint weights.");
    std::stable_sort(found.begin(), found.end(),
                     [](const auto& a, const auto& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
    const float first = found[0].second, second = found.size() > 1 ? found[1].second : 0.0f;
    const float lost = 1.0f - (first + second) / total;
    if (lost > 0.05f) {
        dropped.count++;
        dropped.most = std::max(dropped.most, lost);
    }
    const auto share = static_cast<std::uint8_t>(std::lround(second / (first + second) * 255.0f));
    // Joint numbers above 255 cannot be cooked; a skin that large is refused.
    v.joints = {static_cast<std::uint8_t>(std::min(found[0].first, 255u)),
                static_cast<std::uint8_t>(std::min(share ? found[1].first : found[0].first, 255u))};
    v.weights = {static_cast<std::uint8_t>(255 - share), share};
}

bool drawable(const cgltf_primitive& primitive)
{
    if (primitive.type != cgltf_primitive_type_triangles) return false;
    for (std::size_t a = 0; a < primitive.attributes_count; a++)
        if (primitive.attributes[a].type == cgltf_attribute_type_position) return true;
    return false;
}

const cgltf_texture* baseTexture(const cgltf_primitive& primitive)
{
    const cgltf_material* m = primitive.material;
    return m && m->has_pbr_metallic_roughness ? m->pbr_metallic_roughness.base_color_texture.texture : nullptr;
}

// What tells base colour images apart: the image, or the texture that names
// none this cooker reads. Null without a base colour texture.
const void* imageKey(const cgltf_primitive& primitive)
{
    const cgltf_texture* t = baseTexture(primitive);
    if (!t) return nullptr;
    return t->image ? static_cast<const void*>(t->image) : static_cast<const void*>(t);
}

// One per different image that a drawn triangle uses, in the order they are met.
std::vector<const cgltf_texture*> usedImages(const cgltf_data& data)
{
    std::vector<const cgltf_texture*> out;
    std::vector<const void*> keys;
    for (std::size_t n = 0; n < data.nodes_count; n++) {
        const cgltf_mesh* mesh = data.nodes[n].mesh;
        for (std::size_t p = 0; mesh && p < mesh->primitives_count; p++) {
            const void* key = drawable(mesh->primitives[p]) ? imageKey(mesh->primitives[p]) : nullptr;
            if (!key || std::find(keys.begin(), keys.end(), key) != keys.end()) continue;
            keys.push_back(key);
            out.push_back(baseTexture(mesh->primitives[p]));
        }
    }
    return out;
}

// The bytes of a base colour image. Never throws: a problem is recorded.
Surfaces::Image readImage(const fs::path& file, const cgltf_texture& texture, std::size_t number)
{
    Surfaces::Image out;
    out.label = "image " + std::to_string(number + 1);
    const cgltf_image* image = texture.image;
    if (!image) {
        out.problem = "is in a format the cooker does not read";
        return out;
    }
    if (image->name && *image->name) out.label = image->name;
    else if (image->uri && !isData(image->uri)) out.label = image->uri;
    try {
        if (image->buffer_view) {
            const auto* start = static_cast<const std::uint8_t*>(image->buffer_view->buffer->data) + image->buffer_view->offset;
            out.bytes.assign(start, start + image->buffer_view->size);
        } else if (isData(image->uri)) {
            const std::string uri = image->uri;
            const std::size_t comma = uri.find(',');
            if (comma == std::string::npos || uri.rfind(";base64", comma) == std::string::npos) fail("is not base64 data");
            std::size_t length = uri.size() - comma - 1;
            while (length && uri[comma + length] == '=') length--;
            const std::size_t size = length * 3 / 4;
            const cgltf_options options{};
            void* decoded = nullptr;
            if (!size || cgltf_load_buffer_base64(&options, size, uri.c_str() + comma + 1, &decoded) != cgltf_result_success)
                fail("is damaged base64 data");
            const auto* start = static_cast<const std::uint8_t*>(decoded);
            out.bytes.assign(start, start + size);
            std::free(decoded);
        } else if (image->uri) {
            const std::string content = readFile(file.parent_path() / localUri(image->uri));
            out.bytes.assign(content.begin(), content.end());
        }
        if (out.bytes.empty()) out.problem = "is empty";
    } catch (const std::exception& error) {
        out.problem = std::string("cannot be read (") + error.what() + ")";
    }
    return out;
}

std::vector<Vertex> gltfVertices(const fs::path& file, const std::string& name, std::vector<std::string>& warnings, Surfaces* surfaces)
{
    const std::string bytes = readFile(file);
    const Gltf data = parseGltf(file, bytes);
    if (!loadBuffers(file, data.get())) fail(name + ": the glTF data is missing or inconsistent.");

    std::vector<Vertex> out;
    bool skipped = false;
    Dropped dropped;
    std::vector<const void*> images;
    if (surfaces) {
        for (const cgltf_texture* t : usedImages(*data)) {
            images.push_back(t->image ? static_cast<const void*>(t->image) : static_cast<const void*>(t));
            surfaces->images.push_back(readImage(file, *t, surfaces->images.size()));
        }
    }
    const cgltf_material* first = nullptr;
    bool any = false;
    for (std::size_t n = 0; n < data->nodes_count; n++) {
        const cgltf_node& node = data->nodes[n];
        if (!node.mesh) continue;
        float m[16];
        cgltf_node_transform_world(&node, m);
        // As glTF says, a skinned node's own transform is ignored: its vertices
        // are in the skin's bind space. (Files with several skins stay as they
        // were imported before: the engine cannot animate them.)
        if (node.skin && data->skins_count == 1) {
            static const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            std::copy_n(identity, 16, m);
        }
        const bool mirrored = dot({m[0], m[1], m[2]}, cross({m[4], m[5], m[6]}, {m[8], m[9], m[10]})) < 0;
        for (std::size_t p = 0; p < node.mesh->primitives_count; p++) {
            const cgltf_primitive& primitive = node.mesh->primitives[p];
            const cgltf_accessor *position = nullptr, *normal = nullptr, *uv = nullptr, *color = nullptr;
            for (std::size_t a = 0; a < primitive.attributes_count; a++) {
                const cgltf_attribute& at = primitive.attributes[a];
                if (at.type == cgltf_attribute_type_position) position = at.data;
                else if (at.type == cgltf_attribute_type_normal) normal = at.data;
                else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) uv = at.data;
                else if (at.type == cgltf_attribute_type_color && at.index == 0) color = at.data;
            }
            if (primitive.type != cgltf_primitive_type_triangles || !position) {
                skipped = true;
                continue;
            }
            float factor[4] = {1, 1, 1, 1};
            if (primitive.material && primitive.material->has_pbr_metallic_roughness)
                std::copy_n(primitive.material->pbr_metallic_roughness.base_color_factor, 4, factor);
            const std::size_t count = primitive.indices ? primitive.indices->count : position->count;
            checkCount(out.size() + count);
            if (surfaces) {
                const void* key = imageKey(primitive);
                const auto at = std::find(images.begin(), images.end(), key);
                surfaces->corner.insert(surfaces->corner.end(), count / 3 * 3, key ? static_cast<int>(at - images.begin()) : -1);
                // No material is opaque and single-sided, as glTF says.
                const auto mode = [](const cgltf_material* m) {
                    return m ? static_cast<int>(m->alpha_mode) * 2 + (m->double_sided ? 1 : 0) : 0;
                };
                if (any && mode(primitive.material) != mode(first)) surfaces->mixedModes = true;
                else if (!any) first = primitive.material;
                any = true;
            }
            const std::size_t from = out.size();
            for (std::size_t i = 0; i + 2 < count; i += 3) {
                for (int corner = 0; corner < 3; corner++) {
                    const int k = mirrored && corner ? 3 - corner : corner;
                    const std::size_t index = primitive.indices ? cgltf_accessor_read_index(primitive.indices, i + k) : i + k;
                    if (index >= position->count) fail(name + ": a glTF index is out of range.");
                    Vertex v;
                    float value[4] = {0, 0, 0, 1};
                    cgltf_accessor_read_float(position, index, value, 3);
                    if (!std::isfinite(value[0] + value[1] + value[2])) fail(name + ": a glTF position is not finite.");
                    v.position = point(m, {value[0], value[1], value[2]});
                    if (normal && cgltf_accessor_read_float(normal, index, value, 3)) v.normal = direction(m, {value[0], value[1], value[2]});
                    if (uv && cgltf_accessor_read_float(uv, index, value, 2)) v.uv = {value[0], value[1]};
                    float tint[4] = {1, 1, 1, 1};
                    if (color) cgltf_accessor_read_float(color, index, tint, cgltf_num_components(color->type));
                    for (int c = 0; c < 3; c++) v.color[c] = srgb(tint[c] * factor[c]);
                    v.color[3] = static_cast<std::uint8_t>(std::lround(std::clamp(tint[3] * factor[3], 0.0f, 1.0f) * 255.0f));
                    if (node.skin && data->skins_count == 1) skinWeights(primitive, *node.skin, index, v, name, dropped);
                    out.push_back(v);
                }
            }
            fillNormals(out, from);
        }
    }
    if (skipped) warnings.push_back(name + ": only triangle primitives are imported; others were skipped.");
    if (dropped.count) {
        char most[16];
        std::snprintf(most, sizeof most, "%.2f", static_cast<double>(dropped.most));
        warnings.push_back(name + ": " + std::to_string(dropped.count) + " vertex corners lose more than 0.05 of their weight (up to " +
                           most + "): only the two largest influences are kept.");
    }
    return out;
}

// Interleaves the bits of the three cell coordinates, so nearby triangles sort together.
std::uint32_t morton(const std::uint32_t c[3])
{
    std::uint32_t code = 0;
    for (int bit = 0; bit < 10; bit++)
        for (int k = 0; k < 3; k++) code |= ((c[k] >> bit) & 1u) << (bit * 3 + k);
    return code;
}

void sortSpatially(std::vector<Vertex>& v, const Vec& lo, const Vec& hi)
{
    const float extent = std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]});
    std::vector<std::pair<std::uint32_t, std::size_t>> order;
    for (std::size_t i = 0; i + 2 < v.size(); i += 3) {
        std::uint32_t cell[3];
        for (int k = 0; k < 3; k++) {
            const float centre = (v[i].position[k] + v[i + 1].position[k] + v[i + 2].position[k]) / 3.0f;
            cell[k] = extent > 0 ? static_cast<std::uint32_t>(std::clamp((centre - lo[k]) / extent, 0.0f, 1.0f) * 1023.0f) : 0;
        }
        order.emplace_back(morton(cell), i);
    }
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Vertex> sorted;
    sorted.reserve(v.size());
    for (const auto& entry : order) sorted.insert(sorted.end(), {v[entry.second], v[entry.second + 1], v[entry.second + 2]});
    v = std::move(sorted);
}

Vertex middle(const Vertex& a, const Vertex& b)
{
    Vertex m;
    for (int k = 0; k < 3; k++) m.position[k] = (a.position[k] + b.position[k]) * 0.5f;
    for (int k = 0; k < 2; k++) m.uv[k] = (a.uv[k] + b.uv[k]) * 0.5f;
    m.normal = normalized({a.normal[0] + b.normal[0], a.normal[1] + b.normal[1], a.normal[2] + b.normal[2]});
    for (int k = 0; k < 4; k++) m.color[k] = static_cast<std::uint8_t>((a.color[k] + b.color[k] + 1) / 2);
    return m;
}

// Halves the longest edge until every edge is short. Neighbours halve a shared
// edge at the same points, so no cracks open.
void split(const std::array<Vertex, 3>& t, const float* world, float maxEdge, std::vector<Vertex>& out, int depth)
{
    float longest = 0;
    int edge = 0;
    for (int i = 0; i < 3; i++) {
        const Vec d = point(world, t[(i + 1) % 3].position) - point(world, t[i].position);
        if (dot(d, d) > longest) {
            longest = dot(d, d);
            edge = i;
        }
    }
    if (longest <= maxEdge * maxEdge || depth >= 24) {
        out.insert(out.end(), t.begin(), t.end());
        checkCount(out.size());
        return;
    }
    const Vertex &a = t[edge], &b = t[(edge + 1) % 3], &c = t[(edge + 2) % 3];
    const Vertex m = middle(a, b);
    split({a, m, c}, world, maxEdge, out, depth + 1);
    split({m, b, c}, world, maxEdge, out, depth + 1);
}

} // namespace

Gltf parseGltf(const fs::path& file, const std::string& bytes)
{
    const cgltf_options options{};
    cgltf_data* data = nullptr;
    if (cgltf_parse(&options, bytes.data(), bytes.size(), &data) != cgltf_result_success)
        fail(file.filename().string() + ": not a valid glTF file.");
    return Gltf(data);
}

bool loadBuffers(const fs::path& file, cgltf_data* data)
{
    for (std::size_t i = 0; i < data->buffers_count; i++)
        if (data->buffers[i].uri && !isData(data->buffers[i].uri)) localUri(data->buffers[i].uri);
    const cgltf_options options{};
    return cgltf_load_buffers(&options, data, file.string().c_str()) == cgltf_result_success &&
           cgltf_validate(data) == cgltf_result_success;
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
            Vertex v;
            for (int i = 0; i < 3; i++) {
                v.position[i] = 0.5f * (f[0][i] + c[0] * f[1][i] + c[1] * f[2][i]);
                v.normal[i] = f[0][i];
            }
            v.uv = {(c[0] + 1) * 0.5f, (1 - c[1]) * 0.5f};
            out.push_back(v);
        }
    }
    return out;
}

std::vector<Vertex> quadVertices()
{
    // The front face of the cube, at z = 0.
    std::vector<Vertex> out = cubeVertices();
    out.resize(6);
    for (auto& v : out) v.position[2] = 0;
    return out;
}

std::vector<Vertex> skySphereVertices()
{
    constexpr int kAround = 24, kDown = 12;
    constexpr float kPi = 3.14159265358979f;
    // Column `i` of `kAround` and row `j` of `kDown`. The seam is behind (+z),
    // where the last column repeats the first's place with the other edge of the image.
    const auto at = [](int i, int j) {
        Vertex v;
        v.uv = {float(i) / kAround, float(j) / kDown};
        const float around = (v.uv[0] - 0.5f) * 2 * kPi, down = v.uv[1] * kPi;
        const float ring = j == 0 || j == kDown ? 0.0f : std::sin(down);
        v.position = {ring * std::sin(around), std::cos(down), -ring * std::cos(around)};
        for (int k = 0; k < 3; k++) v.normal[k] = -v.position[k];
        return v;
    };
    std::vector<Vertex> out;
    for (int j = 0; j < kDown; j++) {
        for (int i = 0; i < kAround; i++) {
            // Counter-clockwise from inside. A pole has one triangle a column,
            // and takes the middle of it for its place in the image.
            Vertex a = at(i, j), b = at(i, j + 1), c = at(i + 1, j + 1), d = at(i + 1, j);
            if (j == 0) a.uv[0] = (a.uv[0] + d.uv[0]) * 0.5f;
            if (j == kDown - 1) b.uv[0] = (b.uv[0] + c.uv[0]) * 0.5f;
            if (j != kDown - 1) out.insert(out.end(), {a, b, c});
            else out.insert(out.end(), {a, b, d});
            if (j != 0 && j != kDown - 1) out.insert(out.end(), {a, c, d});
        }
    }
    return out;
}

std::vector<MaterialSource> gltfMaterials(const fs::path& file)
{
    if (!isGltf(file)) return {};
    if (fs::file_size(file) > P2E_MAX_PAK_BYTES)
        fail("Model exceeds the material inspection file limit.");
    const std::string bytes = readFile(file);
    const Gltf data = parseGltf(file, bytes);
    if (data->materials_count >= P2E_MAX_ASSETS)
        fail("Model exceeds the material inspection limit.");

    std::map<const cgltf_material*, std::size_t> index;
    std::map<const void*, std::size_t> users;
    std::vector<const void*> keys;
    std::vector<MaterialSource> result;
    bool buffered = false;
    for (std::size_t i = 0; i < data->images_count; ++i)
        buffered |= data->images[i].buffer_view != nullptr;
    if (buffered) {
        std::size_t total = 0;
        for (std::size_t i = 0; i < data->buffers_count; ++i) {
            if (data->buffers[i].size > P2E_MAX_PAK_BYTES - total)
                fail("Model exceeds the material inspection buffer limit.");
            total += data->buffers[i].size;
        }
        if (!loadBuffers(file, data.get())) fail("Model image buffers are missing or inconsistent.");
    }

    for (std::size_t n = 0; n < data->nodes_count; ++n) {
        const cgltf_mesh* mesh = data->nodes[n].mesh;
        for (std::size_t p = 0; mesh && p < mesh->primitives_count; ++p) {
            const cgltf_primitive& primitive = mesh->primitives[p];
            if (!drawable(primitive)) continue;
            const cgltf_material* m = primitive.material;
            const auto [found, added] = index.try_emplace(m, result.size());
            if (added) {
                MaterialSource source;
                source.name = m && m->name ? m->name : m ? "Material " + std::to_string(found->second + 1) : "Default";
                const cgltf_texture* base = baseTexture(primitive);
                if (m && m->has_pbr_metallic_roughness)
                    std::copy_n(m->pbr_metallic_roughness.base_color_factor, 4, source.color.begin());
                if (m) {
                    const cgltf_texture* slots[] = {base, m->pbr_metallic_roughness.metallic_roughness_texture.texture,
                                                    m->normal_texture.texture, m->occlusion_texture.texture,
                                                    m->emissive_texture.texture};
                    std::set<const void*> images;
                    for (const cgltf_texture* texture : slots)
                        if (texture) images.insert(texture->image ? static_cast<const void*>(texture->image) : texture);
                    source.images = images.size();
                }
                const void* key = imageKey(primitive);
                if (base) {
                    const cgltf_image* image = base->image;
                    bool read = true;
                    if (image && image->uri && !isData(image->uri)) {
                        std::error_code error;
                        const auto size = fs::file_size(file.parent_path() / localUri(image->uri), error);
                        read = !error && size <= P2E_MAX_PAK_BYTES;
                        if (!read) source.image = image->uri;
                    }
                    if (read) {
                        const auto input = readImage(file, *base, found->second);
                        source.image = input.label;
                        int components = 0;
                        if (input.problem.empty())
                            stbi_info_from_memory(input.bytes.data(), static_cast<int>(input.bytes.size()),
                                                  &source.width, &source.height, &components);
                    }
                    ++users[key];
                }
                keys.push_back(key);
                result.push_back(std::move(source));
            }
            for (std::size_t i = 0; i < primitive.attributes_count; ++i)
                if (primitive.attributes[i].type == cgltf_attribute_type_color)
                    result[found->second].vertexColors = true;
        }
    }
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i].shared = keys[i] && users.at(keys[i]) > 1;
    return result;
}

std::vector<Vertex> loadMesh(const fs::path& file, const std::string& name, std::vector<std::string>& warnings, Surfaces* surfaces)
{
    std::string extension = file.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".obj" ? objVertices(readFile(file)) : gltfVertices(file, name, warnings, surfaces);
}

bool isGltf(const fs::path& file)
{
    std::string extension = file.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension == ".gltf" || extension == ".glb";
}

std::size_t gltfImageCount(const fs::path& file)
{
    const std::string bytes = readFile(file);
    const Gltf data = parseGltf(file, bytes);
    return usedImages(*data).size();
}

std::vector<fs::path> gltfImageFiles(const fs::path& file)
{
    const std::string bytes = readFile(file);
    const Gltf data = parseGltf(file, bytes);
    std::vector<fs::path> out;
    for (const cgltf_texture* t : usedImages(*data)) {
        if (!t->image || t->image->buffer_view || !t->image->uri || isData(t->image->uri)) continue;
        try {
            out.push_back(localUri(t->image->uri));
        } catch (const std::exception&) { // outside the folder: the cook says so
        }
    }
    return out;
}

Bytes meshBlob(std::vector<Vertex> vertices, bool colors, std::vector<Vertex>* order)
{
    if (vertices.empty()) fail("Mesh has no triangles.");
    checkCount(vertices.size());
    Vec lo = vertices[0].position, hi = lo;
    for (const auto& v : vertices) {
        for (int i = 0; i < 3; i++) {
            lo[i] = std::min(lo[i], v.position[i]);
            hi[i] = std::max(hi[i], v.position[i]);
        }
    }
    sortSpatially(vertices, lo, hi);

    // Centre of the box around the points, radius to the farthest of them.
    const auto sphere = [&](std::size_t from, std::size_t count) {
        Vec a = vertices[from].position, b = a;
        for (std::size_t i = from; i < from + count; i++) {
            for (int k = 0; k < 3; k++) {
                a[k] = std::min(a[k], vertices[i].position[k]);
                b[k] = std::max(b[k], vertices[i].position[k]);
            }
        }
        std::array<float, 4> s{(a[0] + b[0]) * 0.5f, (a[1] + b[1]) * 0.5f, (a[2] + b[2]) * 0.5f, 0};
        for (std::size_t i = from; i < from + count; i++) {
            const Vec d = vertices[i].position - Vec{s[0], s[1], s[2]};
            s[3] = std::max(s[3], std::sqrt(dot(d, d)));
        }
        return s;
    };

    std::vector<float> positions, uvs, normals, bounds;
    std::vector<std::uint8_t> tints;
    bool tinted = false;
    for (const auto& v : vertices) {
        positions.insert(positions.end(), {v.position[0], v.position[1], v.position[2], 1.0f});
        uvs.insert(uvs.end(), {v.uv[0], v.uv[1], 1.0f, 0.0f});
        normals.insert(normals.end(), {v.normal[0], v.normal[1], v.normal[2], 0.0f});
        tints.insert(tints.end(), v.color.begin(), v.color.end());
        tinted |= v.color != std::array<std::uint8_t, 4>{255, 255, 255, 255};
    }
    for (std::size_t i = 0; i < vertices.size(); i += P2E_MAX_BATCH_VERTICES) {
        const auto s = sphere(i, std::min<std::size_t>(P2E_MAX_BATCH_VERTICES, vertices.size() - i));
        bounds.insert(bounds.end(), s.begin(), s.end());
    }
    const auto all = sphere(0, vertices.size());

    P2eMeshHeader h{};
    h.magic = P2E_MESH_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.vertex_count = static_cast<std::uint32_t>(vertices.size());
    h.batch_vertex_count = P2E_MAX_BATCH_VERTICES;
    for (int i = 0; i < 3; i++) h.bounds_center[i] = all[i];
    h.bounds_radius = all[3];
    Bytes b(sizeof h, 0);
    h.position_offset = append(b, positions.data(), positions.size());
    h.uv_offset = append(b, uvs.data(), uvs.size());
    h.normal_offset = append(b, normals.data(), normals.size());
    if (colors || tinted) h.color_offset = append(b, tints.data(), tints.size());
    h.batch_bounds_offset = append(b, bounds.data(), bounds.size());
    align(b);
    put(b, 0, h);
    if (order) *order = std::move(vertices);
    return b;
}

std::vector<Vertex> meshVertices(const Bytes& blob)
{
    P2eMeshHeader h;
    std::memcpy(&h, blob.data(), sizeof h);
    std::vector<Vertex> out(h.vertex_count);
    for (std::size_t i = 0; i < out.size(); i++) {
        std::memcpy(out[i].position.data(), blob.data() + h.position_offset + i * 16, 12);
        std::memcpy(out[i].uv.data(), blob.data() + h.uv_offset + i * 16, 8);
        std::memcpy(out[i].normal.data(), blob.data() + h.normal_offset + i * 16, 12);
        if (h.color_offset) std::memcpy(out[i].color.data(), blob.data() + h.color_offset + i * 4, 4);
    }
    return out;
}

std::vector<Vertex> bake(const std::vector<Vertex>& vertices, const P2eMat4& world, const BakeSettings& settings)
{
    const float* m = world.m;
    std::vector<Vertex> out;
    for (std::size_t i = 0; i + 2 < vertices.size(); i += 3) {
        std::array<Vertex, 3> t{vertices[i], vertices[i + 1], vertices[i + 2]};
        if (settings.tiling > 0) { // planar mapping across the face's main axis
            const Vec a = point(m, t[0].position);
            const Vec face = cross(point(m, t[1].position) - a, point(m, t[2].position) - a);
            const float x = std::fabs(face[0]), y = std::fabs(face[1]), z = std::fabs(face[2]);
            for (auto& v : t) {
                const Vec p = point(m, v.position);
                if (y >= x && y >= z) v.uv = {p[0], p[2]};
                else if (x >= z) v.uv = {face[0] > 0 ? -p[2] : p[2], -p[1]};
                else v.uv = {face[2] > 0 ? p[0] : -p[0], -p[1]};
                v.uv = {v.uv[0] / settings.tiling, v.uv[1] / settings.tiling};
            }
        }
        split(t, m, settings.maxEdge, out, 0);
    }
    const P2eEnvironment& e = settings.environment;
    for (auto& v : out) {
        const Vec p = point(m, v.position), n = direction(m, v.normal);
        const float sun = std::max(0.0f, n[0] * e.sun_direction[0] + n[1] * e.sun_direction[1] + n[2] * e.sun_direction[2]);
        float light[3];
        for (int c = 0; c < 3; c++) light[c] = e.ambient[c] + e.sun_color[c] * sun;
        for (const auto& l : settings.lights) {
            const Vec to = Vec{l.position[0], l.position[1], l.position[2]} - p;
            const float distance = std::sqrt(dot(to, to));
            if (distance >= l.range) continue;
            const float fade = 1.0f - distance / l.range;
            const float facing = distance > 1e-4f ? std::max(0.0f, dot(n, to) / distance) : 1.0f;
            for (int c = 0; c < 3; c++) light[c] += l.color[c] * fade * fade * facing;
        }
        for (int c = 0; c < 3; c++)
            v.color[c] = static_cast<std::uint8_t>(std::lround(std::clamp(light[c] * v.color[c] / 255.0f, 0.0f, 1.0f) * 255.0f));
    }
    return out;
}

Bytes collisionBlob(const std::vector<Triangle>& triangles)
{
    if (triangles.size() > P2E_MAX_COLLISION_TRIANGLES)
        fail("Static collision has " + std::to_string(triangles.size()) + " triangles; the limit is " +
             std::to_string(P2E_MAX_COLLISION_TRIANGLES) + ". Use box colliders for detailed meshes.");
    float lo[2] = {0, 0}, hi[2] = {0, 0};
    for (std::size_t i = 0; i < triangles.size(); i++) {
        for (int corner = 0; corner < 3; corner++) {
            for (int k = 0; k < 2; k++) {
                const float v = triangles[i][corner * 3 + k * 2];
                if (!i && !corner) lo[k] = hi[k] = v;
                lo[k] = std::min(lo[k], v);
                hi[k] = std::max(hi[k], v);
            }
        }
    }
    P2eCollisionHeader h{};
    h.magic = P2E_COLLISION_MAGIC;
    h.version = P2E_FORMAT_VERSION;
    h.triangle_count = static_cast<std::uint32_t>(triangles.size());
    const float extent = std::max(hi[0] - lo[0], hi[1] - lo[1]);
    h.cell_size = std::max(2.0f, extent / static_cast<float>(P2E_MAX_COLLISION_GRID - 1));
    if (h.cell_size > 1000.0f) fail("The level is too large for the collision grid.");
    h.origin[0] = lo[0];
    h.origin[1] = lo[1];
    const auto cells = [&](float length) {
        return std::min<std::uint32_t>(P2E_MAX_COLLISION_GRID, static_cast<std::uint32_t>(length / h.cell_size) + 1u);
    };
    h.columns = cells(hi[0] - lo[0]);
    h.rows = cells(hi[1] - lo[1]);
    std::vector<std::vector<std::uint16_t>> grid(static_cast<std::size_t>(h.columns) * h.rows);
    for (std::size_t i = 0; i < triangles.size(); i++) {
        std::uint32_t from[2], to[2];
        for (int k = 0; k < 2; k++) {
            const int axis = k * 2;
            const float a = std::min({triangles[i][axis], triangles[i][3 + axis], triangles[i][6 + axis]});
            const float b = std::max({triangles[i][axis], triangles[i][3 + axis], triangles[i][6 + axis]});
            const std::uint32_t limit = (k ? h.rows : h.columns) - 1u;
            from[k] = std::min(limit, static_cast<std::uint32_t>(std::max(0.0f, (a - h.origin[k]) / h.cell_size - 0.01f)));
            to[k] = std::min(limit, static_cast<std::uint32_t>(std::max(0.0f, (b - h.origin[k]) / h.cell_size + 0.01f)));
        }
        for (std::uint32_t z = from[1]; z <= to[1]; z++)
            for (std::uint32_t x = from[0]; x <= to[0]; x++) grid[z * h.columns + x].push_back(static_cast<std::uint16_t>(i));
    }
    std::vector<std::uint32_t> offsets{0};
    std::vector<std::uint16_t> indices;
    for (const auto& cell : grid) {
        indices.insert(indices.end(), cell.begin(), cell.end());
        offsets.push_back(static_cast<std::uint32_t>(indices.size()));
    }
    if (indices.size() > P2E_MAX_COLLISION_INDICES) fail("Static collision is too dense for the grid; use simpler colliders.");
    h.index_count = static_cast<std::uint32_t>(indices.size());
    Bytes b(sizeof h, 0);
    h.triangle_offset = append(b, triangles.data(), triangles.size());
    h.cell_offset = append(b, offsets.data(), offsets.size());
    h.index_offset = append(b, indices.data(), indices.size());
    align(b);
    put(b, 0, h);
    return b;
}

std::vector<fs::path> gltfBuffers(const fs::path& file)
{
    const std::string bytes = readFile(file);
    const Gltf data = parseGltf(file, bytes);
    std::vector<fs::path> out;
    for (std::size_t i = 0; i < data->buffers_count; i++)
        if (data->buffers[i].uri && !isData(data->buffers[i].uri)) out.push_back(localUri(data->buffers[i].uri));
    return out;
}

std::optional<GltfImage> gltfBaseColor(const fs::path& file)
{
    const std::string bytes = readFile(file);
    const Gltf data = parseGltf(file, bytes);
    const cgltf_image* image = nullptr;
    for (std::size_t i = 0; i < data->materials_count; i++) {
        const cgltf_texture* t = data->materials[i].pbr_metallic_roughness.base_color_texture.texture;
        if (!t || !t->image) continue;
        if (image && image != t->image) return std::nullopt;
        image = t->image;
    }
    if (!image) return std::nullopt;
    GltfImage out;
    if (image->buffer_view) {
        if (!loadBuffers(file, data.get())) return std::nullopt;
        const auto* start = static_cast<const std::uint8_t*>(image->buffer_view->buffer->data) + image->buffer_view->offset;
        out.bytes.assign(start, start + image->buffer_view->size);
        out.extension = image->mime_type && std::string(image->mime_type) == "image/jpeg" ? ".jpg" : ".png";
    } else if (image->uri && !isData(image->uri)) {
        const fs::path source = file.parent_path() / localUri(image->uri);
        const std::string content = readFile(source);
        out.bytes.assign(content.begin(), content.end());
        out.extension = source.extension().string();
    } else {
        return std::nullopt;
    }
    return out;
}

} // namespace p2e
