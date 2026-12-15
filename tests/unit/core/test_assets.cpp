#include <cstring>
#include <string>

#include "areas.hpp"
#include "harness.hpp"

static std::string glb(const std::string& json, const std::string& binary)
{
    std::string text = json, data = binary, out = "glTF";
    text.resize((text.size() + 3) / 4 * 4, ' ');
    data.resize((data.size() + 3) / 4 * 4, '\0');
    const auto word = [&out](std::size_t v) {
        for (int i = 0; i < 4; i++) out.push_back(static_cast<char>((v >> (8 * i)) & 255));
    };
    word(2);
    word(12 + 8 + text.size() + 8 + data.size());
    word(text.size());
    out += "JSON" + text;
    word(data.size());
    out += std::string("BIN\0", 4) + data;
    return out;
}

void gltfTests(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Models");
    const float corners[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    const std::string binary(reinterpret_cast<const char*>(corners), sizeof corners);
    // One red triangle under a node that moves it two units along x.
    const auto document = [](const std::string& buffer) {
        return std::string(R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],)") +
               R"("nodes":[{"mesh":0,"translation":[2,0,0]}],"meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],)" +
               R"("materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1]}}],)" +
               R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}],)" +
               R"("bufferViews":[{"buffer":0,"byteLength":36}],"buffers":[{"byteLength":36)" + buffer + "}]}";
    };
    p2e::writeFileAtomic(dir / "one.glb", glb(document(""), binary));
    p2e::writeFileAtomic(dir / "two.gltf", document(R"(,"uri":"two.bin")"));
    p2e::writeFileAtomic(dir / "two.bin", binary);
    p2e::writeFileAtomic(dir / "out.gltf", document(R"(,"uri":"../two.bin")"));
    p2e::writeFileAtomic(dir / "short.glb", glb(document(""), binary.substr(0, 12)));

    for (const char* file : {"one.glb", "two.gltf"}) {
        const p2e::Id id = project.importAsset(dir / file);
        p2e::Scene scene = p2e::starterScene();
        scene.entities[1].mesh->mesh = id;
        const p2e::CookResult cooked = p2e::cook(project, scene);
        const auto data = aligned(cooked.pak);
        P2ePak pak{};
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        const P2eMeshHeader* mesh = nullptr;
        for (std::uint32_t i = 0; i < pak.header->asset_count; i++)
            if (pak.entries[i].type == P2E_ASSET_MESH) mesh = static_cast<const P2eMeshHeader*>(p2e_pak_blob(&pak, i));
        CHECK(mesh && mesh->vertex_count == 3 && mesh->color_offset != 0);
        if (!mesh || !mesh->color_offset) continue;
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(mesh);
        CHECK(std::fabs(mesh->bounds_center[0] - 2.5f) < 1e-4f && bytes[mesh->color_offset] == 255 && bytes[mesh->color_offset + 1] == 0);
    }
    for (const char* file : {"out.gltf", "short.glb"}) {
        bool refused = false;
        try {
            const p2e::Id id = project.importAsset(dir / file);
            p2e::Scene scene = p2e::starterScene();
            scene.entities[1].mesh->mesh = id;
            p2e::cook(project, scene);
        } catch (const std::exception&) {
            refused = true;
        }
        CHECK(refused);
    }
}

// A 16x8 image with `colors` distinct colours, as an uncompressed 32-bit TGA.
static std::string tga(int colors)
{
    std::string out{0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 8, 0, 32, 0x28};
    for (int i = 0; i < 16 * 8; i++) {
        const int c = i % colors;
        out += static_cast<char>(c);     // B
        out += static_cast<char>(c * 3); // G
        out += static_cast<char>(c * 7); // R
        out += static_cast<char>(255);
    }
    return out;
}

void textureTests(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Indexed");
    p2e::Scene scene = p2e::loadScene(project);
    const auto cooked = [&](int colors, p2e::TextureFormat format, std::uint32_t psm, std::size_t gsBytes, bool exact) {
        p2e::writeFileAtomic(dir / "in.tga", tga(colors));
        const p2e::Id id = project.importAsset(dir / "in.tga");
        project.setTextureFormat(id, format);
        CHECK(p2e::loadProject(dir / "project.p2proj").findAsset(id)->format == format); // persisted
        p2e::Scene s = scene;
        for (auto& e : s.entities) {
            if (e.mesh) e.mesh->texture = id;
            if (e.sprite) e.sprite->texture = id;
        }
        const p2e::CookResult r = p2e::cook(project, s);
        auto data = aligned(r.pak);
        P2ePak pak{};
        CHECK(p2e_pak_open(&pak, data.data(), r.pak.size()) == P2E_OK);
        CHECK(r.textureBytes == gsBytes);
        CHECK(r.warnings.empty() == exact);
        for (std::uint32_t i = 0; i < pak.header->asset_count; i++) {
            if (pak.entries[i].asset_id != id) continue;
            const auto* t = static_cast<const P2eTextureHeader*>(p2e_pak_blob(&pak, i));
            CHECK(t->psm == psm);
            std::vector<std::uint8_t> rgba(16 * 8 * 4);
            p2e_texture_rgba(t, rgba.data());
            if (!exact) continue;
            for (int p = 0; p < 16 * 8; p++) {
                const int c = p % colors;
                CHECK(rgba[p * 4] == static_cast<std::uint8_t>(c * 7) && rgba[p * 4 + 1] == static_cast<std::uint8_t>(c * 3) &&
                      rgba[p * 4 + 2] == c && rgba[p * 4 + 3] == 128);
            }
        }
        fuzz(r.pak, 2000);
    };
    cooked(10, p2e::TextureFormat::Rgba32, P2E_PSMCT32, 8192, true);
    cooked(10, p2e::TextureFormat::Auto, P2E_PSMT4, 2 * 8192, true);    // texture page + CLUT page
    cooked(40, p2e::TextureFormat::Auto, P2E_PSMT8, 2 * 8192, true);
    cooked(10, p2e::TextureFormat::Indexed8, P2E_PSMT8, 2 * 8192, true);
    cooked(40, p2e::TextureFormat::Indexed4, P2E_PSMT4, 2 * 8192, false);
    static_assert(P2E_TEXTURE_PAGES(P2E_PSMCT32, 256u, 256u) == 32u);
    static_assert(P2E_TEXTURE_PAGES(P2E_PSMT8, 256u, 256u) == 8u);
    static_assert(P2E_TEXTURE_PAGES(P2E_PSMT4, 256u, 256u) == 4u);
    static_assert(P2E_CLUT_BYTES(0u) == 0u && P2E_CLUT_BYTES(32u) == 8192u && P2E_CLUT_BYTES(33u) == 16384u);
}
