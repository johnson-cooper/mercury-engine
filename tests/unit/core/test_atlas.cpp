// Models with several textures (contract C19): the atlas, where the UVs land in
// it, every case that cannot use one, and that other projects cook as before.
// The models are written here; none is a committed file.
#include <array>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "areas.hpp"
#include "budget.hpp"
#include "harness.hpp"
#include "mesh.hpp"

using json = nlohmann::json;

namespace {

using Rgb = std::array<std::uint8_t, 3>;
constexpr Rgb kRed{230, 40, 20}, kGreen{30, 200, 60}, kBlue{40, 60, 220}, kGold{240, 200, 30}, kPink{240, 90, 190},
    kWhite{255, 255, 255};

// An uncompressed 32-bit TGA of one colour, or of four quadrants.
std::string tga(int w, int h, Rgb color, bool quadrants = false)
{
    std::string out{0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    out += static_cast<char>(w & 255);
    out += static_cast<char>(w >> 8);
    out += static_cast<char>(h & 255);
    out += static_cast<char>(h >> 8);
    out += static_cast<char>(32);
    out += static_cast<char>(0x28); // top row first
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            Rgb c = color;
            if (quadrants) c = y < h / 2 ? (x < w / 2 ? kRed : kGreen) : (x < w / 2 ? kBlue : kGold);
            out += static_cast<char>(c[2]);
            out += static_cast<char>(c[1]);
            out += static_cast<char>(c[0]);
            out += static_cast<char>(255);
        }
    }
    return out;
}

enum class Source { View, Data, File, Missing, NoSource, Broken };
struct Picture {
    std::string bytes;
    Source source = Source::View;
    std::string file = {}; // of Source::File and Source::Missing
};
// One quad, one unit wide, at x = 2 * its place in the list.
struct Part {
    int image = -1;           // -1: no base colour texture
    float uv = 1;             // the far corner's UV
    std::array<float, 4> factor{1, 1, 1, 1};
    const char* alpha = nullptr;
    bool doubleSided = false;
};

std::string base64(const std::string& bytes)
{
    static const char* const kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        unsigned v = 0;
        for (std::size_t k = 0; k < 3; k++) v = v << 8 | (i + k < bytes.size() ? static_cast<unsigned char>(bytes[i + k]) : 0u);
        for (int k = 0; k < 4; k++) out += i + k <= bytes.size() ? kDigits[v >> (18 - 6 * k) & 63] : '=';
    }
    return out;
}

// Writes a .glb, and the image files it names beside it.
void writeModel(const fs::path& file, const std::vector<Picture>& pictures, const std::vector<Part>& parts)
{
    std::string bin;
    json views = json::array(), accessors = json::array();
    const auto view = [&](const void* data, std::size_t bytes) {
        views.push_back({{"buffer", 0}, {"byteOffset", bin.size()}, {"byteLength", bytes}});
        bin.append(static_cast<const char*>(data), bytes);
        while (bin.size() % 4) bin += '\0';
        return views.size() - 1;
    };
    json images = json::array(), textures = json::array(), materials = json::array(), primitives = json::array();
    for (const Picture& p : pictures) {
        json image = json::object();
        if (p.source == Source::View) image = {{"bufferView", view(p.bytes.data(), p.bytes.size())}, {"mimeType", "image/png"}};
        if (p.source == Source::Broken) image = {{"bufferView", view("not an image", 12)}, {"mimeType", "image/png"}};
        if (p.source == Source::Data) image = {{"uri", "data:image/png;base64," + base64(p.bytes)}};
        if (p.source == Source::File || p.source == Source::Missing) image = {{"uri", p.file}};
        if (p.source == Source::File) {
            fs::create_directories((file.parent_path() / p.file).parent_path());
            p2e::writeFileAtomic(file.parent_path() / p.file, p.bytes);
        }
        if (p.source == Source::NoSource) {
            textures.push_back(json::object());
        } else {
            textures.push_back({{"source", images.size()}});
            images.push_back(image);
        }
    }
    for (std::size_t i = 0; i < parts.size(); i++) {
        const Part& part = parts[i];
        const float x = 2.0f * static_cast<float>(i), t = part.uv;
        const float positions[18] = {x, 0, 0, x + 1, 0, 0, x + 1, 1, 0, x, 0, 0, x + 1, 1, 0, x, 1, 0};
        const float uvs[12] = {0, t, t, t, t, 0, 0, t, t, 0, 0, 0};
        const auto add = [&](const void* data, std::size_t bytes, const char* type) {
            accessors.push_back({{"bufferView", view(data, bytes)}, {"componentType", 5126}, {"count", 6}, {"type", type}});
            return accessors.size() - 1;
        };
        const std::size_t position = add(positions, sizeof positions, "VEC3");
        accessors[position]["min"] = {x, 0, 0};
        accessors[position]["max"] = {x + 1, 1, 0};
        json pbr = {{"baseColorFactor", part.factor}};
        if (part.image >= 0) pbr["baseColorTexture"] = {{"index", part.image}};
        json material = {{"pbrMetallicRoughness", pbr}, {"doubleSided", part.doubleSided}};
        if (part.alpha) material["alphaMode"] = part.alpha;
        materials.push_back(material);
        primitives.push_back({{"attributes", {{"POSITION", position}, {"TEXCOORD_0", add(uvs, sizeof uvs, "VEC2")}}}, {"material", i}});
    }
    json document = {{"asset", {{"version", "2.0"}}},
                     {"scene", 0},
                     {"scenes", {{{"nodes", {0}}}}},
                     {"nodes", {{{"mesh", 0}}}},
                     {"meshes", {{{"primitives", primitives}}}},
                     {"materials", materials},
                     {"accessors", accessors},
                     {"bufferViews", views},
                     {"buffers", {{{"byteLength", bin.size()}}}}};
    if (!textures.empty()) document["textures"] = textures;
    if (!images.empty()) document["images"] = images;
    std::string text = document.dump(), out = "glTF";
    text.resize((text.size() + 3) / 4 * 4, ' ');
    const auto word = [&out](std::size_t v) {
        for (int i = 0; i < 4; i++) out.push_back(static_cast<char>((v >> (8 * i)) & 255));
    };
    word(2);
    word(12 + 8 + text.size() + 8 + bin.size());
    word(text.size());
    out += "JSON" + text;
    word(bin.size());
    out += std::string("BIN\0", 4) + bin;
    p2e::writeFileAtomic(file, out);
}

struct Cooked {
    p2e::CookResult result;
    std::vector<Block> data;
    P2ePak pak{};

    std::vector<P2eMeshInstance> instances() const
    {
        const auto* h = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, pak.header->startup_scene));
        const auto* m = reinterpret_cast<const P2eMeshInstance*>(reinterpret_cast<const std::uint8_t*>(h) + h->section[P2E_SEC_MESH].offset);
        return {m, m + h->section[P2E_SEC_MESH].count};
    }
    std::size_t count(std::uint32_t type) const
    {
        std::size_t n = 0;
        for (std::uint32_t i = 0; i < pak.header->asset_count; i++) n += pak.entries[i].type == type;
        return n;
    }
    bool warned(const char* part) const
    {
        for (const auto& w : result.warnings)
            if (w.find(part) != std::string::npos) return true;
        return false;
    }
    const P2eTextureHeader* texture(std::uint32_t entry) const
    {
        return entry == P2E_NONE ? nullptr : static_cast<const P2eTextureHeader*>(p2e_pak_blob(&pak, entry));
    }
};

std::unique_ptr<Cooked> run(const p2e::Project& project, const p2e::Scene& scene, p2e::CookCache* cache = nullptr)
{
    auto out = std::make_unique<Cooked>();
    out->result = p2e::cook(project, scene, cache);
    out->data = aligned(out->result.pak);
    CHECK(p2e_pak_open(&out->pak, out->data.data(), out->result.pak.size()) == P2E_OK);
    return out;
}

struct Corner {
    std::array<float, 3> position;
    std::array<float, 2> uv;
    std::array<std::uint8_t, 3> color;
};

// The corners of the quad at place `part`, as cooked.
std::vector<Corner> quad(const Cooked& c, std::uint32_t mesh, int part)
{
    const auto* h = static_cast<const P2eMeshHeader*>(p2e_pak_blob(&c.pak, mesh));
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(h);
    std::vector<Corner> out;
    for (std::uint32_t i = 0; i + 2 < h->vertex_count; i += 3) {
        std::array<Corner, 3> t{};
        float middle = 0;
        for (int k = 0; k < 3; k++) {
            std::memcpy(t[k].position.data(), bytes + h->position_offset + (i + k) * 16, 12);
            std::memcpy(t[k].uv.data(), bytes + h->uv_offset + (i + k) * 16, 8);
            t[k].color = {255, 255, 255};
            if (h->color_offset) std::memcpy(t[k].color.data(), bytes + h->color_offset + (i + k) * 4, 3);
            middle += t[k].position[0] / 3;
        }
        if (middle > 2.0f * part - 0.5f && middle < 2.0f * part + 1.5f) out.insert(out.end(), t.begin(), t.end());
    }
    return out;
}

// Whether every texel bilinear filtering would read at (u, v) has this colour.
bool shows(const P2eTextureHeader* t, float u, float v, Rgb color)
{
    std::vector<std::uint8_t> rgba(std::size_t(t->width) * t->height * 4);
    p2e_texture_rgba(t, rgba.data());
    const float x = u * static_cast<float>(t->width) - 0.5f, y = v * static_cast<float>(t->height) - 0.5f;
    for (int dy = 0; dy < 2; dy++) {
        for (int dx = 0; dx < 2; dx++) {
            const int tx = (static_cast<int>(std::floor(x)) + dx + static_cast<int>(t->width)) % static_cast<int>(t->width);
            const int ty = (static_cast<int>(std::floor(y)) + dy + static_cast<int>(t->height)) % static_cast<int>(t->height);
            const std::uint8_t* p = &rgba[(std::size_t(ty) * t->width + tx) * 4];
            if (p[0] != color[0] || p[1] != color[1] || p[2] != color[2] || p[3] != 128) return false;
        }
    }
    return true;
}

// Every corner and the middle of each triangle of a quad show one colour.
bool painted(const Cooked& c, const P2eMeshInstance& instance, int part, Rgb color)
{
    const std::vector<Corner> corners = quad(c, instance.mesh, part);
    const P2eTextureHeader* t = c.texture(instance.texture);
    if (corners.size() != 6 || !t) return false;
    bool all = true;
    for (std::size_t i = 0; i < 6; i += 3) {
        float u = 0, v = 0;
        for (std::size_t k = i; k < i + 3; k++) {
            all &= shows(t, corners[k].uv[0], corners[k].uv[1], color);
            u += corners[k].uv[0] / 3;
            v += corners[k].uv[1] / 3;
        }
        all &= shows(t, u, v, color);
    }
    return all;
}

// The UVs as the model file has them.
bool unmoved(const Cooked& c, std::uint32_t mesh, int part, float far = 1)
{
    const std::vector<Corner> corners = quad(c, mesh, part);
    bool all = corners.size() == 6;
    for (const Corner& k : corners)
        for (int i = 0; i < 2; i++) all &= k.uv[i] == 0 || k.uv[i] == far;
    return all;
}

struct Fixture {
    fs::path dir;
    p2e::Project project;
    p2e::Scene scene;
    int number = 0;

    explicit Fixture(const fs::path& root) : dir(root / "project")
    {
        project = p2e::createProject(dir, "Atlas");
        scene = p2e::loadScene(project);
        scene.entities[1].spin.reset();
        scene.entities[1].transform3d = p2e::Transform3D{};
        scene.entities.pop_back(); // the badge, whose texture would count in GS memory
    }
    p2e::Id import(const std::vector<Picture>& pictures, const std::vector<Part>& parts)
    {
        const fs::path source = dir.parent_path() / ("source" + std::to_string(++number)) / ("model" + std::to_string(number) + ".glb");
        fs::create_directories(source.parent_path());
        writeModel(source, pictures, parts);
        return project.importAsset(source);
    }
    // The cube of the starter scene as `model`, without a texture.
    p2e::Scene with(p2e::Id model) const
    {
        p2e::Scene s = scene;
        s.entities[1].mesh->mesh = model;
        s.entities[1].mesh->texture = 0;
        return s;
    }
};

// Three images of different sizes and ways of storing them, and a part without one.
const std::vector<Picture> kThree{{tga(16, 16, kRed)}, {tga(32, 16, kGreen), Source::Data}, {tga(8, 8, kBlue), Source::File, "maps/blue.tga"}};
const std::vector<Part> kFour{{0}, {1}, {2}, {-1, 1, {0.5f, 1, 1, 1}}};

void builds(const fs::path& dir)
{
    Fixture f(dir);
    const p2e::Id model = f.import(kThree, kFour);
    CHECK(fs::exists(f.dir / "assets/maps/blue.tga")); // an image file comes with its model
    p2e::CookCache cache;
    const auto c = run(f.project, f.with(model), &cache);
    CHECK(c->result.warnings.empty() && c->result.blockers.empty());
    CHECK(c->count(P2E_ASSET_TEXTURE) == 1 && c->count(P2E_ASSET_MESH) == 1); // the plain mesh is not packed
    const auto instances = c->instances();
    CHECK(instances.size() == 1 && instances[0].texture != P2E_NONE);
    if (instances.size() != 1 || instances[0].texture == P2E_NONE) return;
    const P2eMeshInstance m = instances[0];
    CHECK(c->pak.entries[m.texture].asset_id == model && c->pak.entries[m.mesh].asset_id != model);
    CHECK(c->result.assets[m.texture].name.find("(atlas)") != std::string::npos);
    const P2eTextureHeader* t = c->texture(m.texture);
    CHECK(t && t->psm == P2E_PSMCT32 && t->width <= 64 && t->height <= 64);
    CHECK(painted(*c, m, 0, kRed) && painted(*c, m, 1, kGreen) && painted(*c, m, 2, kBlue) && painted(*c, m, 3, kWhite));
    // The base colour factor stays in the vertex colours.
    for (const Corner& k : quad(*c, m.mesh, 3)) CHECK(k.color[0] < 200 && k.color[1] == 255);
    for (const Corner& k : quad(*c, m.mesh, 0)) CHECK(k.color[0] == 255 && k.color[1] == 255);
    CHECK(c->result.atlases.count(model) == 1 && c->result.textureBytes == c->result.atlases.at(model));

    // From the cache and afresh, the same bytes.
    CHECK(run(f.project, f.with(model), &cache)->result.pak == c->result.pak);
    CHECK(run(f.project, f.with(model))->result.pak == c->result.pak);

    // Two renderers of one model share the atlas and the mapped mesh.
    p2e::Scene two = f.with(model);
    p2e::Entity copy = two.entities[1];
    copy.id = p2e::newId();
    two.entities.push_back(copy);
    const auto shared = run(f.project, two);
    CHECK(shared->count(P2E_ASSET_TEXTURE) == 1 && shared->count(P2E_ASSET_MESH) == 1);

    // A chosen texture keeps the model's UVs and that texture; both can be there.
    p2e::Scene chosen = two;
    chosen.entities.back().mesh->texture = p2e::kBuiltinChecker;
    const auto both = run(f.project, chosen);
    CHECK(both->result.warnings.empty() && both->count(P2E_ASSET_TEXTURE) == 2 && both->count(P2E_ASSET_MESH) == 2);
    for (const P2eMeshInstance& i : both->instances()) {
        const bool checker = both->pak.entries[i.texture].asset_id == p2e::kBuiltinChecker;
        CHECK(checker == unmoved(*both, i.mesh, 0));
        CHECK(checker == (both->pak.entries[i.mesh].asset_id == model));
    }

    // The budget report lists the atlas, with the model's format to change.
    f.project.setTextureFormat(model, p2e::TextureFormat::Auto);
    CHECK(p2e::loadProject(f.dir / "project.p2proj").findAsset(model)->format == p2e::TextureFormat::Auto);
    const auto indexed = run(f.project, f.with(model));
    const P2eTextureHeader* i = indexed->texture(indexed->instances()[0].texture);
    CHECK(i && i->psm == P2E_PSMT4);
    CHECK(painted(*indexed, indexed->instances()[0], 0, kRed) && painted(*indexed, indexed->instances()[0], 2, kBlue));
    const p2e::BudgetReport report = p2e::analyzeBudget(f.project, indexed->result);
    CHECK(report.textures.size() == 1 && report.textures[0].id == model && report.textures[0].imported);
    CHECK(report.textures[0].name.find("(atlas)") != std::string::npos);
    fuzz(indexed->result.pak, 500);

    // Only an imported glTF model has a format besides textures.
    for (const p2e::Id id : {p2e::kBuiltinCube, p2e::kBuiltinChecker}) {
        bool refused = false;
        try {
            f.project.setTextureFormat(id, p2e::TextureFormat::Auto);
        } catch (const std::exception&) {
            refused = true;
        }
        CHECK(refused);
    }
    p2e::writeFileAtomic(dir / "flat.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    const p2e::Id obj = f.project.importAsset(dir / "flat.obj");
    bool refused = false;
    try {
        f.project.setTextureFormat(obj, p2e::TextureFormat::Auto);
    } catch (const std::exception&) {
        refused = true;
    }
    CHECK(refused);
}

// Where the four colours of an image end up: inside its own cell, the right way round.
void quadrants(const fs::path& dir)
{
    Fixture f(dir);
    const p2e::Id model = f.import({{tga(64, 64, {}, true)}, {tga(64, 64, kPink)}}, {{0}, {1}});
    const auto c = run(f.project, f.with(model));
    const P2eMeshInstance m = c->instances()[0];
    const P2eTextureHeader* t = c->texture(m.texture);
    CHECK(t != nullptr);
    if (!t) return;
    CHECK(t->width == 128 && t->height == 64);
    CHECK(painted(*c, m, 1, kPink));
    int found = 0;
    for (const Corner& k : quad(*c, m.mesh, 0)) {
        // (0, 0) of the model's UVs is the red quadrant, (1, 1) the gold one.
        const bool right = k.position[0] > 0.5f, top = k.position[1] > 0.5f;
        found += shows(t, k.uv[0], k.uv[1], top ? (right ? kGreen : kRed) : (right ? kGold : kBlue));
    }
    CHECK(found == 6);
}

void sizes(const fs::path& dir)
{
    Fixture f(dir);
    const auto atlas = [&](int images, int side, std::uint32_t width, std::uint32_t height, const char* note) {
        std::vector<Picture> pictures;
        std::vector<Part> parts;
        for (int i = 0; i < images; i++) {
            pictures.push_back({tga(side, side, {static_cast<std::uint8_t>(20 * i + 10), 90, 120})});
            parts.push_back({i});
        }
        const p2e::Id model = f.import(pictures, parts);
        const auto c = run(f.project, f.with(model));
        const P2eMeshInstance m = c->instances()[0];
        const P2eTextureHeader* t = c->texture(m.texture);
        CHECK(t && t->width == width && t->height == height);
        for (int i = 0; i < images; i++) CHECK(painted(*c, m, i, {static_cast<std::uint8_t>(20 * i + 10), 90, 120}));
        CHECK(note ? c->warned(note) : c->result.warnings.empty());
    };
    atlas(2, 256, 512, 256, nullptr);
    atlas(4, 256, 512, 512, nullptr);
    atlas(5, 256, 512, 256, "(256x256, 256x256, 256x256, 256x256, 256x256) do not fit a 512x512 atlas; they are cooked at 128x128");
    atlas(2, 512, 512, 256, "cooked at 256x256, 256x256"); // two of the largest halve once
    atlas(2, 100, 256, 128, nullptr); // powers of two, as a texture of its own would be
}

// Each case that cannot use an atlas: a warning, and the instance as before.
void cannot(const fs::path& dir)
{
    Fixture f(dir);
    const std::vector<Picture> two{{tga(16, 16, kRed)}, {tga(16, 16, kGreen)}};
    const auto plain = [&](p2e::Id model, const p2e::Scene& scene, const char* why, float far = 1) {
        const auto c = run(f.project, scene);
        const auto instances = c->instances();
        CHECK(instances.size() == 1 && instances[0].texture == P2E_NONE);
        CHECK(c->count(P2E_ASSET_TEXTURE) == 0 && c->result.atlases.empty() && c->result.blockers.empty());
        CHECK(c->warned(why));
        if (!c->warned(why))
            for (const auto& w : c->result.warnings) std::printf("  warning: %s\n", w.c_str());
        if (scene.entities[1].mesh->lighting != p2e::Lighting::Baked) {
            CHECK(c->pak.entries[instances[0].mesh].asset_id == model && unmoved(*c, instances[0].mesh, 0, far));
        }
    };
    // Tiling in the UVs.
    const p2e::Id tiled = f.import(two, {{0, 2}, {1}});
    plain(tiled, f.with(tiled), "UVs outside 0..1", 2);
    const p2e::Id below = f.import(two, {{0, -1}, {1}});
    plain(below, f.with(below), "UVs outside 0..1", -1);
    // Rounding just past the edge is not tiling; neither is a part without a texture.
    for (const std::vector<Part>& parts : {std::vector<Part>{{0, 1.0005f}, {1}}, std::vector<Part>{{0}, {1}, {-1, 5}}}) {
        const auto c = run(f.project, f.with(f.import(two, parts)));
        CHECK(c->result.warnings.empty() && painted(*c, c->instances()[0], 0, kRed));
        if (parts.size() == 3) CHECK(painted(*c, c->instances()[0], 2, kWhite));
    }

    const p2e::Id good = f.import(two, {{0}, {1}});
    // Baked with Tiling (m); Baked alone keeps the atlas.
    p2e::Scene baked = f.with(good);
    baked.entities[1].mesh->lighting = p2e::Lighting::Baked;
    const auto lit = run(f.project, baked);
    CHECK(lit->result.warnings.empty() && painted(*lit, lit->instances()[0], 1, kGreen));
    baked.entities[1].mesh->tiling = 1;
    plain(good, baked, "Baked with Tiling (m)");
    // Tiling does nothing without Baked.
    p2e::Scene unbaked = f.with(good);
    unbaked.entities[1].mesh->tiling = 1;
    CHECK(run(f.project, unbaked)->instances()[0].texture != P2E_NONE);

    // Images that cannot be read.
    const std::vector<std::pair<Picture, const char*>> bad{
        {{"", Source::Missing, "gone.png"}, "gone.png cannot be read"},
        {{"", Source::Broken}, "not a supported image"},
        {{"", Source::NoSource}, "in a format the cooker does not read"},
        {{"", Source::Data}, "cannot be read"},
        {{"", Source::Missing, "../outside.png"}, "outside.png cannot be read"},
        {{tga(16, 16, kRed).substr(0, 40)}, "model"},
    };
    for (const auto& [picture, why] : bad) {
        const p2e::Id model = f.import({{tga(16, 16, kRed)}, picture}, {{0}, {1}});
        plain(model, f.with(model), why);
    }

    // More images than the smallest cells fill 512x512 with.
    std::vector<Picture> many(4097, {tga(1, 1, kRed)});
    std::vector<Part> quads;
    for (int i = 0; i < 4097; i++) quads.push_back({i});
    const p2e::Id crowd = f.import(many, quads);
    plain(crowd, f.with(crowd), "more images than a 512x512 atlas holds");
}

void detail(const fs::path& dir)
{
    Fixture f(dir);
    const std::vector<Picture> two{{tga(16, 16, kRed)}, {tga(16, 16, kGreen)}};
    const p2e::Id near = f.import(two, {{0}, {1}});
    const p2e::Id nearBare = f.import(two, {{0}, {1}, {-1}});
    // A level of detail with one of the images, listed in another order.
    const p2e::Id fewer = f.import({{tga(16, 16, kGreen)}}, {{0}, {0}});
    const p2e::Id bare = f.import({}, {{-1}, {-1}});
    const p2e::Id other = f.import({{tga(16, 16, kBlue)}}, {{0}});
    const auto level = [&](p2e::Id model, p2e::Id coarse) {
        p2e::Scene s = f.with(model);
        s.entities[1].mesh->lods[0] = {coarse, 10};
        return s;
    };
    const auto lodMesh = [](const Cooked& c) {
        const auto* h = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&c.pak, c.pak.header->startup_scene));
        const auto* lods = reinterpret_cast<const P2eLod*>(reinterpret_cast<const std::uint8_t*>(h) + h->section[P2E_SEC_LOD].offset);
        return lods[0].mesh[0];
    };
    for (const auto& [model, coarse] : {std::pair{near, fewer}, std::pair{nearBare, bare}}) {
        const auto c = run(f.project, level(model, coarse));
        CHECK(c->result.warnings.empty() && c->instances()[0].texture != P2E_NONE);
        P2eMeshInstance far = c->instances()[0];
        far.mesh = lodMesh(*c);
        CHECK(painted(*c, far, 0, coarse == bare ? kWhite : kGreen));
    }
    for (const auto& [coarse, why] : {std::pair<p2e::Id, const char*>{other, "which the atlas does not hold"},
                                      std::pair<p2e::Id, const char*>{bare, "no white cell"},
                                      std::pair<p2e::Id, const char*>{p2e::kBuiltinCube, "no white cell"}}) {
        const auto c = run(f.project, level(near, coarse));
        CHECK(c->instances()[0].texture == P2E_NONE && c->result.atlases.empty() && c->warned(why));
    }
}

void differentModes(const fs::path& dir)
{
    Fixture f(dir);
    const std::vector<Picture> two{{tga(16, 16, kRed)}, {tga(16, 16, kGreen)}};
    for (const std::vector<Part>& parts :
         {std::vector<Part>{{0}, {1, 1, {1, 1, 1, 1}, "BLEND"}}, std::vector<Part>{{0}, {1, 1, {1, 1, 1, 1}, nullptr, true}}}) {
        const auto c = run(f.project, f.with(f.import(two, parts)));
        CHECK(c->warned("alpha mode or double-sidedness") && c->instances()[0].texture != P2E_NONE);
        CHECK(c->instances()[0].flags == 0); // the renderer's setting, as before
    }
}

// Models with one image or none cook as before: no atlas, and the model's UVs.
void asBefore(const fs::path& dir)
{
    Fixture f(dir);
    for (const auto& [pictures, parts] :
         {std::pair{std::vector<Picture>{{tga(16, 16, kRed)}}, std::vector<Part>{{0}, {0}, {-1}}},
          std::pair{std::vector<Picture>{}, std::vector<Part>{{-1}, {-1}}},
          // Two images, of which the drawn triangles use one.
          std::pair{std::vector<Picture>{{tga(16, 16, kRed)}, {tga(16, 16, kGreen)}}, std::vector<Part>{{1}, {-1}}}}) {
        const p2e::Id model = f.import(pictures, parts);
        const auto c = run(f.project, f.with(model));
        CHECK(c->result.warnings.empty() && c->result.atlases.empty() && c->instances()[0].texture == P2E_NONE);
        CHECK(c->count(P2E_ASSET_TEXTURE) == 0 && c->pak.entries[c->instances()[0].mesh].asset_id == model);
        CHECK(unmoved(*c, c->instances()[0].mesh, 0));
    }
}

// Over the GS budget: the atlas is left out if that lets the project build.
void budget(const fs::path& dir)
{
    Fixture f(dir);
    std::vector<Picture> pictures;
    std::vector<Part> parts;
    for (int i = 0; i < 4; i++) {
        pictures.push_back({tga(256, 256, {static_cast<std::uint8_t>(40 * i + 40), 100, 100})});
        parts.push_back({i});
    }
    const p2e::Id model = f.import(pictures, parts); // a 1024 KiB atlas
    CHECK(run(f.project, f.with(model))->result.atlases.count(model) == 1);

    p2e::writeFileAtomic(dir / "wall.tga", tga(512, 256, kBlue)); // 512 KiB
    const p2e::Id wall = f.project.importAsset(dir / "wall.tga");
    p2e::Scene s = f.with(model);
    p2e::Entity other = s.entities[1];
    other.id = p2e::newId();
    other.mesh->mesh = p2e::kBuiltinCube;
    other.mesh->texture = wall;
    s.entities.push_back(other);
    const auto c = run(f.project, s);
    CHECK(c->result.blockers.empty() && c->result.atlases.empty() && c->count(P2E_ASSET_TEXTURE) == 1);
    CHECK(c->warned("does not fit beside the rest"));
    // An indexed format brings it back.
    f.project.setTextureFormat(model, p2e::TextureFormat::Indexed8);
    const auto fits = run(f.project, s);
    CHECK(fits->result.blockers.empty() && fits->result.atlases.count(model) == 1);
    f.project.setTextureFormat(model, p2e::TextureFormat::Rgba32);

    // A project over the budget without any atlas is reported as it is, atlas and all.
    for (int i = 0; i < 2; i++) {
        p2e::writeFileAtomic(dir / "more.tga", tga(512, 512, kGold));
        p2e::Entity more = other;
        more.id = p2e::newId();
        more.mesh->texture = f.project.importAsset(dir / "more.tga");
        s.entities.push_back(more);
    }
    const auto over = run(f.project, s);
    CHECK(!over->result.blockers.empty() && over->result.atlases.count(model) == 1);
    CHECK(!over->warned("does not fit beside the rest"));
}

// A skinned character drawn from an atlas keeps its vertex order.
void skinned(const fs::path& dir)
{
    Fixture f(dir);
    json document = json::parse(p2e::readFile(fs::path(P2E_FIXTURE_DIR) / "skin" / "character.gltf"));
    json primitive = document.at("meshes")[0].at("primitives")[0];
    primitive.at("attributes").erase("TEXCOORD_0");
    json primitives = json::array();
    document["images"] = json::array();
    document["textures"] = json::array();
    document["materials"] = json::array();
    for (int i = 0; i < 2; i++) {
        document["images"].push_back({{"uri", "data:image/png;base64," + base64(tga(16, 16, i ? kGreen : kRed))}});
        document["textures"].push_back({{"source", i}});
        document["materials"].push_back({{"pbrMetallicRoughness", {{"baseColorTexture", {{"index", i}}}}}});
        primitive["material"] = i;
        primitives.push_back(primitive);
    }
    document["meshes"][0]["primitives"] = primitives;
    p2e::writeFileAtomic(dir / "hero.gltf", document.dump());
    const p2e::Id model = f.project.importAsset(dir / "hero.gltf");
    p2e::Scene s = f.with(model);
    s.entities[1].skin.emplace();
    const auto atlas = run(f.project, s);
    s.entities[1].mesh->texture = p2e::kBuiltinChecker;
    const auto chosen = run(f.project, s);
    CHECK(atlas->result.blockers.empty() && atlas->result.atlases.count(model) == 1);
    const auto skin = [](const Cooked& c) {
        for (std::uint32_t i = 0; i < c.pak.header->asset_count; i++)
            if (c.pak.entries[i].type == P2E_ASSET_SKIN) {
                const auto* p = static_cast<const std::uint8_t*>(p2e_pak_blob(&c.pak, i));
                return std::vector<std::uint8_t>(p, p + c.pak.entries[i].size);
            }
        return std::vector<std::uint8_t>{};
    };
    CHECK(!skin(*atlas).empty() && skin(*atlas) == skin(*chosen));
    const auto positions = [](const Cooked& c) {
        const auto* h = static_cast<const P2eMeshHeader*>(p2e_pak_blob(&c.pak, c.instances()[0].mesh));
        const auto* p = reinterpret_cast<const std::uint8_t*>(h) + h->position_offset;
        return std::vector<std::uint8_t>(p, p + h->vertex_count * 16);
    };
    CHECK(positions(*atlas) == positions(*chosen));
}

// Image files of the same name as another model's get a folder of their own.
void sameNames(const fs::path& dir)
{
    Fixture f(dir);
    const auto model = [&](Rgb a, Rgb b) {
        return f.import({{tga(16, 16, a), Source::File, "maps/a.tga"}, {tga(16, 16, b), Source::File, "maps/b.tga"}}, {{0}, {1}});
    };
    const p2e::Id first = model(kRed, kGreen), again = model(kRed, kGreen), second = model(kBlue, kGold);
    CHECK(f.project.findAsset(first)->path.parent_path() == "assets");
    CHECK(f.project.findAsset(again)->path.parent_path() == "assets"); // the same images are shared
    CHECK(f.project.findAsset(second)->path.parent_path() != "assets");
    for (const auto& [id, color] : {std::pair{first, kRed}, std::pair{second, kBlue}}) {
        const auto c = run(f.project, f.with(id));
        CHECK(c->result.warnings.empty() && painted(*c, c->instances()[0], 0, color));
    }
}

} // namespace

void atlasTests(const fs::path& dir)
{
    const auto in = [&](const char* name) {
        const fs::path d = dir / name;
        fs::create_directories(d);
        return d;
    };
    builds(in("builds"));
    quadrants(in("quadrants"));
    sizes(in("sizes"));
    cannot(in("cannot"));
    detail(in("detail"));
    differentModes(in("modes"));
    asBefore(in("before"));
    budget(in("budget"));
    skinned(in("skinned"));
    sameNames(in("names"));
}
