// Project round trip, cooking, runtime loading and corrupt-input handling.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <random>
#include <vector>

#include "audio.hpp"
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
    int cameras = 0, meshes = 0, sprites = 0, rotated = 0;
    bool outside = false; // a quad left the canvas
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
    r.draw_quads = [](void* c, uint32_t, const P2eQuad* q, uint32_t count, const uint8_t*) {
        auto* rec = static_cast<Recorder*>(c);
        rec->sprites += static_cast<int>(count);
        for (uint32_t i = 0; i < count; i++)
            if (q[i].x0 < 0 || q[i].y0 < 0 || q[i].x1 > P2E_CANVAS_WIDTH || q[i].y1 > P2E_CANVAS_HEIGHT || count > P2E_MAX_QUADS_PER_DRAW)
                rec->outside = true;
    };
    r.draw_sprite = [](void* c, const P2eSpriteDraw*) { static_cast<Recorder*>(c)->rotated++; };
    p2e_world_draw(&world, &r);
    return 1;
}

// Random corruption either fails cleanly or stays memory-safe. Build with
// -DP2E_ASAN=ON to have out-of-bounds reads detected.
static void fuzz(const std::vector<std::uint8_t>& original, int rounds)
{
    std::mt19937 rng(12345);
    for (int i = 0; i < rounds; i++) {
        std::vector<std::uint8_t> copy = original;
        const std::size_t headerArea = copy.size() < 900 ? copy.size() : 900;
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
}

static void adpcm()
{
    p2e::Wave wave;
    wave.rate = 22050;
    for (int i = 0; i < 2000; i++) wave.samples.push_back(static_cast<std::int16_t>(12000 * std::sin(i * 0.13)));
    const p2e::Wave back = p2e::parseWav(p2e::writeWav(wave));
    CHECK(back.rate == wave.rate && back.samples == wave.samples);
    const auto blocks = p2e::encodeAdpcm(wave.samples, true);
    CHECK(blocks.size() == (2000 + 27) / 28 * 16);
    CHECK(blocks[1] == 6 && blocks[17] == 2 && blocks[blocks.size() - 15] == 3); // loop start, loop, loop end
    CHECK(p2e::encodeAdpcm(wave.samples, false)[1] == 0);
    const auto decoded = p2e::decodeAdpcm(blocks.data(), blocks.size());
    double signal = 0, noise = 0;
    for (std::size_t i = 0; i < wave.samples.size(); i++) {
        signal += double(wave.samples[i]) * wave.samples[i];
        noise += double(wave.samples[i] - decoded[i]) * (wave.samples[i] - decoded[i]);
    }
    CHECK(noise < signal / 1000); // better than 30 dB
}

struct Game {
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld w{};
    const P2ePlayer* player = nullptr;

    bool load(const std::vector<std::uint8_t>& bytes)
    {
        data = aligned(bytes);
        if (p2e_pak_open(&pak, data.data(), bytes.size()) != P2E_OK) return false;
        arena.assign(p2e_pak_world_memory(&pak) / 16 + 1, Block{});
        return start(pak.header->startup_scene);
    }
    bool start(std::uint32_t scene)
    {
        if (p2e_world_init(&w, &pak, scene, arena.data(), arena.size() * 16) != P2E_OK) return false;
        player = reinterpret_cast<const P2ePlayer*>(reinterpret_cast<const std::uint8_t*>(w.scene) + w.scene->section[P2E_SEC_PLAYER].offset);
        return true;
    }
    float* position() { return w.entities[player->entity].position; }
    void step(int frames, std::uint32_t buttons = 0)
    {
        const P2eInput input{buttons, 0, 0, 0, 0};
        for (int i = 0; i < frames; i++) p2e_world_update(&w, 1.0f / 60.0f, &input);
    }
    void place(float x, float y)
    {
        position()[0] = x;
        position()[1] = y;
        w.player.velocity[0] = w.player.velocity[1] = 0;
        w.player.grounded = 0;
        w.sound_count = 0;
    }
};

static void platformer(const fs::path& dir)
{
    const p2e::Project project = p2e::createPlatformerProject(dir, "Platformer");
    const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project));
    CHECK(cooked.blockers.empty() && cooked.warnings.empty());
    CHECK(cooked.pak == p2e::cook(project, p2e::loadScene(project)).pak);
    Game g;
    CHECK(g.load(cooked.pak));
    CHECK(g.w.collectibles > 5 && g.w.collected == 0 && g.w.scene->music != P2E_NONE);

    // The player falls one tile and stands on the ground (top at y = 384).
    g.step(60);
    CHECK(g.w.player.grounded && std::fabs(g.position()[1] - (384 - 15)) < 0.01f && g.w.player.clip == P2E_CLIP_IDLE);
    const float x0 = g.position()[0];
    g.step(30, P2E_PAD_RIGHT);
    CHECK(std::fabs(g.position()[0] - x0 - 100) < 1 && g.w.player.clip == P2E_CLIP_RUN && !g.w.player.facing_left);
    g.step(5, P2E_PAD_LEFT);
    CHECK(g.w.player.facing_left);

    // A held jump goes higher than a tap, plays a sound once and lands again.
    const auto apex = [&](int held) {
        g.step(30);
        const float ground = g.position()[1];
        float top = ground;
        g.w.sound_count = 0;
        for (int i = 0; i < 60; i++) {
            g.step(1, i < held ? P2E_PAD_CROSS : 0);
            top = std::min(top, g.position()[1]);
        }
        CHECK(g.w.sound_count == 1 && g.w.player.grounded && std::fabs(g.position()[1] - ground) < 0.01f);
        return ground - top;
    };
    const float tap = apex(1), full = apex(40);
    CHECK(full > 96 && full < 112 && tap > 5 && tap < full - 30);

    // A one-way plank (x 13..16 tiles, top y = 288) is passed from below, then stood on.
    g.place(14 * 32 + 16, 384 - 15);
    g.step(5);
    g.step(25, P2E_PAD_CROSS);
    g.step(40);
    CHECK(g.w.player.grounded && std::fabs(g.position()[1] - (288 - 15)) < 0.01f);

    // Running into a brick wall stops at its face (x = 22 tiles).
    g.place(21 * 32, 384 - 15);
    g.step(60, P2E_PAD_RIGHT);
    CHECK(std::fabs(g.position()[0] - (22 * 32 - 10)) < 0.01f);

    // Coins are taken once. (The plank above already picked one up.)
    const auto taken = g.w.collected;
    CHECK(taken > 0);
    g.place(7 * 32 + 16, 10 * 32 + 16);
    g.step(1);
    CHECK(g.w.collected == taken + 1 && g.w.sound_count == 1);
    g.place(7 * 32 + 16, 10 * 32 + 16);
    g.step(1);
    CHECK(g.w.collected == taken + 1 && g.w.sound_count == 0);

    // Spikes send the player back to the start.
    g.place(11 * 32 + 16, 13 * 32);
    g.step(1);
    CHECK(std::fabs(g.position()[0] - (2 * 32 + 16)) < 0.01f && g.w.sound_count == 1);

    // The camera follows and stays inside the level.
    CHECK(g.w.camera[0] == 0 && g.w.camera[1] == 0);
    g.place(40 * 32, 200);
    g.step(1);
    CHECK(g.w.camera[0] == 40 * 32 - 320 && g.w.camera[1] == 0);
    g.place(63 * 32, 200);
    g.step(1);
    CHECK(g.w.camera[0] == 64 * 32 - 640);
    Recorder rec;
    CHECK(runFrames(g.pak, rec));
    CHECK(rec.sprites > 50 && !rec.outside && rec.meshes == 0);

    // The flag asks for the second level, and its flag leads back.
    const std::uint32_t first = g.w.scene_entry;
    g.place(62 * 32 + 16, 11 * 32 - 15);
    g.step(1);
    CHECK(g.w.next_scene != P2E_NONE && g.w.next_scene != first);
    CHECK(g.start(g.w.next_scene));
    g.step(60);
    CHECK(g.w.player.grounded && g.w.next_scene == P2E_NONE);
    g.place(62 * 32 + 16, 11 * 32 - 15);
    g.step(1);
    CHECK(g.w.next_scene == first);

    fuzz(cooked.pak, 3000);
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
    CHECK(rec.cameras == 1 && rec.meshes == 2 && rec.sprites == 1 && rec.rotated == 0);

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
        const std::size_t entity = entry[0].offset + sh->section[P2E_SEC_ENTITY].offset;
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

    fuzz(cooked.pak, 20000);

    fs::remove_all(dir);
    adpcm();
    platformer(dir);
    fs::remove_all(dir);
    std::printf(failures ? "%d check(s) failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
