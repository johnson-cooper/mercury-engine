// Project round trip, cooking, runtime loading and corrupt-input handling.
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <random>
#include <vector>

#include "cook.hpp"
#include "p2e/runtime.h"

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(x)                                                        \
    do {                                                                \
        if (!(x)) {                                                     \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x);    \
            failures++;                                                 \
        }                                                               \
    } while (0)

struct alignas(16) Block { unsigned char b[16]; };

static std::vector<Block> aligned(const std::vector<std::uint8_t>& bytes)
{
    std::vector<Block> out((bytes.size() + 15) / 16);
    if (!bytes.empty()) std::memcpy(out.data(), bytes.data(), bytes.size());
    return out;
}

struct Recorder {
    int cameras = 0, meshes = 0, sprites = 0;
};

static int runFrames(const P2ePak& pak, Recorder& rec)
{
    std::vector<Block> arena(p2e_world_memory(&pak, pak.header->startup_scene) / 16 + 1);
    P2eWorld world;
    if (p2e_world_init(&world, &pak, pak.header->startup_scene, arena.data(), arena.size() * 16) != P2E_OK) return 0;
    const P2eInput input{};
    for (int i = 0; i < 4; i++) p2e_world_update(&world, 1.0f / 60.0f, &input);
    P2eRenderer r{};
    r.ctx = &rec;
    r.set_camera = [](void* c, const P2eMat4*, float, float, float) { static_cast<Recorder*>(c)->cameras++; };
    r.draw_mesh = [](void* c, uint32_t, uint32_t, const P2eMat4*, const uint8_t*) { static_cast<Recorder*>(c)->meshes++; };
    r.draw_sprite = [](void* c, const P2eSprite*) { static_cast<Recorder*>(c)->sprites++; };
    p2e_world_draw(&world, &r);
    return 1;
}

int main()
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-test-" + p2e::idToString(p2e::newId()));
    p2e::Project project = p2e::createProject(dir, "Test");

    // Document round trip is lossless.
    p2e::Scene scene = p2e::loadScene(project);
    CHECK(scene.entities.size() == 3);
    CHECK(p2e::sceneToJson(p2e::sceneFromJson(p2e::sceneToJson(scene))) == p2e::sceneToJson(scene));

    // Import an OBJ with a quad face and negative indices.
    p2e::writeFileAtomic(dir / "quad.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nf -4/1 -3/1 -2/1 -1/1\n");
    const p2e::Id quad = project.importAsset(dir / "quad.obj");
    p2e::Entity extra;
    extra.id = p2e::newId();
    extra.name = "Quad";
    extra.parent = scene.entities[1].id;
    extra.transform3d = p2e::Transform3D{};
    extra.mesh = p2e::MeshRenderer{quad, 0, {255, 255, 255, 255}};
    scene.entities.insert(scene.entities.begin(), extra); // child listed before parent

    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.pak == p2e::cook(project, scene).pak); // deterministic
    auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    Recorder rec;
    CHECK(runFrames(pak, rec));
    CHECK(rec.cameras == 1 && rec.meshes == 2 && rec.sprites == 1);

    // Cycles and missing references are reported, not cooked.
    p2e::Scene bad = scene;
    bad.entities[0].parent = bad.entities[0].id;
    bool threw = false;
    try { p2e::cook(project, bad); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
    bad = scene;
    bad.entities[0].mesh->mesh = 999999;
    threw = false;
    try { p2e::cook(project, bad); } catch (const std::exception&) { threw = true; }
    CHECK(threw);

    // Non-finite floats and degenerate quaternions are rejected at load.
    {
        const auto* header = reinterpret_cast<const P2ePakHeader*>(data.data());
        const auto* entry = reinterpret_cast<const P2ePakEntry*>(cooked.pak.data() + header->entry_offset);
        const auto* sh = reinterpret_cast<const P2eSceneHeader*>(cooked.pak.data() + entry[0].offset);
        const std::size_t entity = entry[0].offset + sh->entity_offset;
        const std::uint32_t nan = 0x7FC00000u;
        std::vector<std::uint8_t> copy = cooked.pak;
        std::memcpy(copy.data() + entity + offsetof(P2eEntity, position), &nan, 4);
        auto block = aligned(copy);
        CHECK(p2e_pak_open(&pak, block.data(), copy.size()) == P2E_ERR_FORMAT);
        copy = cooked.pak;
        std::memset(copy.data() + entity + offsetof(P2eEntity, rotation), 0, 16);
        block = aligned(copy);
        CHECK(p2e_pak_open(&pak, block.data(), copy.size()) == P2E_ERR_FORMAT);
    }

    // Math: a matrix times its inverse is the identity.
    P2eMat4 m, inv, id;
    const float t[3] = {1, -2, 3}, q[4] = {0.0f, 0.70710678f, 0.0f, 0.70710678f}, s[3] = {2, 1, 0.5f};
    p2e_mat4_from_trs(&m, t, q, s);
    CHECK(p2e_mat4_inverse_affine(&inv, &m));
    p2e_mat4_mul(&id, &m, &inv);
    for (int i = 0; i < 16; i++) CHECK(std::fabs(id.m[i] - (i % 5 == 0 ? 1.0f : 0.0f)) < 1e-5f);

    // Truncated input never passes.
    for (std::size_t n = 0; n < cooked.pak.size(); n += 7) CHECK(p2e_pak_open(&pak, data.data(), n) != P2E_OK);

    // Random corruption either fails cleanly or stays memory-safe. Build with
    // -DP2E_ASAN=ON to have out-of-bounds reads detected.
    std::mt19937 rng(12345);
    for (int i = 0; i < 20000; i++) {
        std::vector<std::uint8_t> copy = cooked.pak;
        const std::size_t headerArea = copy.size() < 600 ? copy.size() : 600;
        for (unsigned k = 0; k < 1 + rng() % 4; k++) copy[rng() % (i % 2 ? copy.size() : headerArea)] = static_cast<std::uint8_t>(rng());
        // Exact-size heap block so the sanitizer sees the true bound.
        std::unique_ptr<Block[]> block(new Block[copy.size() / 16]);
        std::memcpy(block.get(), copy.data(), copy.size());
        P2ePak p{};
        if (p2e_pak_open(&p, block.get(), copy.size()) == P2E_OK) {
            Recorder r;
            runFrames(p, r);
        }
    }

    fs::remove_all(dir);
    std::printf(failures ? "%d check(s) failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
