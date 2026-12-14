// Project round trip, cooking, runtime loading and corrupt-input handling.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <random>
#include <vector>

#include "art.hpp"
#include "audio.hpp"
#include "budget.hpp"
#include "cook.hpp"
#include "p2e/game.h"
#include "p2e/runtime.h"
#include "p2e/save.h"
#include "telemetry.hpp"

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
    bool blended = false, unordered = false;
    std::uint32_t culled = 0;
};

static void draw(const P2eWorld& world, Recorder& rec);

static const P2eBehaviour* boundBehaviours = nullptr;
static std::uint32_t boundCount = 0;

static int runFrames(const P2ePak& pak, Recorder& rec)
{
    std::vector<Block> arena(p2e_world_memory(&pak, pak.header->startup_scene) / 16 + 1);
    P2eWorld world;
    if (p2e_world_init(&world, &pak, pak.header->startup_scene, arena.data(), arena.size() * 16) != P2E_OK) return 0;
    P2eGame game{};
    if (boundBehaviours) p2e_world_bind(&world, boundBehaviours, boundCount, &game);
    const P2eInput input{};
    for (int i = 0; i < (boundBehaviours ? 20 : 4); i++) {
        p2e_world_update(&world, 1.0f / 60.0f, &input);
        if (boundBehaviours) p2e_save_service(&world, nullptr);
    }
    draw(world, rec);
    return 1;
}

static void draw(const P2eWorld& world, Recorder& rec)
{
    P2eRenderer r{};
    r.ctx = &rec;
    r.set_view = [](void* c, const P2eView*) { static_cast<Recorder*>(c)->cameras++; };
    r.draw_mesh = [](void* c, const P2eMeshDraw* m) {
        auto* rec = static_cast<Recorder*>(c);
        rec->meshes++;
        const bool later = (m->flags & (P2E_MAT_BLEND | P2E_MAT_ADDITIVE)) != 0;
        if (rec->blended && !later) rec->unordered = true; // blended meshes come last
        rec->blended |= later;
    };
    r.draw_quads = [](void* c, uint32_t, const P2eQuad* q, uint32_t count, const uint8_t*) {
        auto* rec = static_cast<Recorder*>(c);
        rec->sprites += static_cast<int>(count);
        for (uint32_t i = 0; i < count; i++)
            if (q[i].x0 < 0 || q[i].y0 < 0 || q[i].x1 > P2E_CANVAS_WIDTH || q[i].y1 > P2E_CANVAS_HEIGHT || count > P2E_MAX_QUADS_PER_DRAW)
                rec->outside = true;
    };
    r.draw_sprite = [](void* c, const P2eSpriteDraw*) { static_cast<Recorder*>(c)->rotated++; };
    rec.culled = p2e_world_draw(&world, &r);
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

// A first-person scene driven through the runtime.
struct Walk {
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld w{};
    const P2eFpsPlayer* player = nullptr;

    bool load(const std::vector<std::uint8_t>& bytes)
    {
        data = aligned(bytes);
        if (p2e_pak_open(&pak, data.data(), bytes.size()) != P2E_OK) return false;
        arena.assign(p2e_pak_world_memory(&pak) / 16 + 1, Block{});
        if (p2e_world_init(&w, &pak, pak.header->startup_scene, arena.data(), arena.size() * 16) != P2E_OK) return false;
        player = reinterpret_cast<const P2eFpsPlayer*>(reinterpret_cast<const std::uint8_t*>(w.scene) +
                                                       w.scene->section[P2E_SEC_FPS_PLAYER].offset);
        return w.scene->section[P2E_SEC_FPS_PLAYER].count == 1;
    }
    float* position() { return w.entities[player->entity].position; }
    void step(int frames, P2eInput input = {})
    {
        for (int i = 0; i < frames; i++) p2e_world_update(&w, 1.0f / 60.0f, &input);
    }
    // Stands the player with the feet at `floor`, looking along `yaw` (0 is -z).
    void place(float x, float floor, float z, float yaw = 0)
    {
        position()[0] = x;
        position()[1] = floor + player->eye_height;
        position()[2] = z;
        w.player.yaw = yaw;
        w.player.rise = 0;
        w.sound_count = 0;
        step(1);
    }
    float feet() { return position()[1] - player->eye_height; }
};

static void firstPerson(const fs::path& dir)
{
    const p2e::Project project = p2e::createFirstPersonProject(dir, "Station");
    const p2e::Scene scene = p2e::loadScene(project);
    CHECK(p2e::sceneToJson(p2e::sceneFromJson(p2e::sceneToJson(scene))) == p2e::sceneToJson(scene));
    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty() && cooked.warnings.empty());
    CHECK(cooked.pak == p2e::cook(project, scene).pak);
    Walk g;
    CHECK(g.load(cooked.pak));
    CHECK(g.w.collectibles == 3 && g.w.scene->collision != P2E_NONE && g.w.scene->music != P2E_NONE);
    const float quarter = 1.5707963f;
    const P2eInput ahead{0, 0, -1, 0, 0};

    g.step(30);
    CHECK(g.w.player.grounded && std::fabs(g.feet()) < 0.001f);
    const float down[3] = {0, -1, 0};
    float normal[3];
    CHECK(std::fabs(p2e_world_raycast(&g.w, g.position(), down, 10, normal) - 1.5f) < 0.001f && normal[1] > 0.99f);
    CHECK(p2e_world_raycast(&g.w, g.position(), down, 1, nullptr) < 0);

    // Walking: four units a second, forward is -z, turning with the right stick.
    g.step(60, ahead);
    CHECK(std::fabs(g.position()[2] - 0) < 0.05f && std::fabs(g.position()[0]) < 0.001f);
    g.step(30, {0, 0, 0, 1, 0});
    CHECK(std::fabs(g.w.player.yaw + 1.2f) < 0.01f);
    g.step(200, {0, 0, 0, 0, 1});
    CHECK(std::fabs(g.w.player.pitch + 1.4f) < 0.001f);

    // Walls stop the body a radius short, and a diagonal approach slides along.
    g.place(0, 0, 3, -quarter);
    g.step(200, ahead);
    CHECK(std::fabs(g.position()[0] - 5.7f) < 0.02f && std::fabs(g.position()[2] - 3) < 0.02f);
    g.place(5, 0, 3, -quarter * 0.5f);
    g.step(30, ahead);
    CHECK(std::fabs(g.position()[0] - 5.7f) < 0.02f && g.position()[2] < 2.0f);

    // A jump leaves the ground, plays once and lands.
    g.place(0, 0, 2);
    g.step(1, {P2E_PAD_CROSS, 0, 0, 0, 0});
    CHECK(!g.w.player.grounded && g.w.sound_count == 1);
    float top = g.feet();
    for (int i = 0; i < 60; i++) {
        g.step(1);
        top = std::max(top, g.feet());
    }
    CHECK(top > 0.7f && top < 1.0f && g.w.player.grounded && std::fabs(g.feet()) < 0.001f);

    // Stairs are climbed by walking.
    g.place(1.5f, 0, -25, -quarter);
    CHECK(g.w.collected == 0);
    g.step(60, ahead);
    CHECK(g.position()[0] > 4.5f && std::fabs(g.feet() - 1.2f) < 0.01f && g.w.collected == 1);
    g.step(55, {0, 0, 1, 0, 0}); // and walked back down
    CHECK(g.position()[0] < 2.2f && g.w.player.grounded && g.feet() < 0.31f);

    // The bay door is shut, and the console ignores a player without the cells.
    g.place(0, 0, -26.5f);
    g.step(120, ahead);
    CHECK(std::fabs(g.position()[2] + 27.75f) < 0.03f);
    g.place(-2.5f, 0, -26.9f);
    g.step(1, {P2E_PAD_SQUARE, 0, 0, 0, 0});
    CHECK(g.w.sound_count == 0);

    const auto collect = [&](float x, float floor, float z, std::uint32_t total) {
        g.place(x, floor, z);
        CHECK(g.w.collected == total);
    };
    collect(4.1f, 0.3f, -1.9f, 2); // the second cell was picked up on the gantry
    collect(-7.2f, 1.8f, -15.8f, 3);

    g.place(-2.5f, 0, -26.9f);
    g.step(5);
    CHECK(g.w.sound_count == 0); // still needs the button
    g.step(1, {P2E_PAD_SQUARE, 0, 0, 0, 0});
    CHECK(g.w.sound_count == 1);
    g.step(120);
    g.place(0, 0, -26.5f);
    g.step(60, ahead);
    CHECK(g.position()[2] < -30.0f && g.w.next_scene == P2E_NONE); // through the raised door

    // Coolant and the sentry send the player back to the start.
    g.place(-5.4f, 0, -21);
    CHECK(std::fabs(g.position()[2] - 4) < 0.1f && g.w.collected == 3);

    g.place(0, 0, -32);
    CHECK(g.w.next_scene == g.w.scene_entry);

    Recorder rec;
    CHECK(runFrames(g.pak, rec));
    CHECK(rec.cameras == 1 && rec.meshes > 20 && rec.sprites > 10 && !rec.outside && rec.blended && !rec.unordered);
    // From the lift, facing away from the level, most of it is out of view.
    g.place(0, 0, -31.0f, 3.14159265f);
    g.step(1);
    g.place(0, 0, -33.0f);
    Recorder away;
    draw(g.w, away);
    CHECK(away.culled > 20 && away.meshes > 0 && away.meshes < rec.meshes);

    fuzz(cooked.pak, 1500);
}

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

static void gltf(const fs::path& dir)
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

static void indexedTextures(const fs::path& dir)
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

// --- Gameplay -----------------------------------------------------------------
namespace play {

enum { Starts, Updates, Ticks, Entered, Left, Pings, Destroyed, BulletStarts, Spawned, Refused, Stale };

static void add(P2eWorld* w, int var) { p2e_set_var(w, var, p2e_var(w, var) + 1); }

static const P2eBehaviour table[] = {
    {"counter",
     [](P2eWorld* w, P2eScript* s) {
         add(w, Starts);
         p2e_timer(w, s->entity, p2e_hash("tick"), 0.1f, 1);
     },
     [](P2eWorld* w, P2eScript*, float) { add(w, Updates); }, nullptr,
     [](P2eWorld* w, P2eScript*, const P2eEvent* e) {
         if (e->name == p2e_hash("tick")) add(w, Ticks);
         if (e->name == p2e_hash("ping")) add(w, Pings);
     },
     nullptr},
    {"zone", nullptr, nullptr, [](P2eWorld* w, P2eScript*, int entered) { add(w, entered ? Entered : Left); }, nullptr, nullptr},
    {"bullet",
     [](P2eWorld* w, P2eScript* s) {
         add(w, BulletStarts);
         if (s->state.i[0] != 0) add(w, Stale);
         p2e_timer(w, s->entity, p2e_hash("die"), 0.2f, 0);
     },
     [](P2eWorld* w, P2eScript* s, float dt) {
         s->state.i[0]++;
         p2e_position(w, s->entity)[0] += s->param[0] * dt;
     },
     nullptr,
     [](P2eWorld* w, P2eScript* s, const P2eEvent* e) {
         if (e->name == p2e_hash("die")) p2e_despawn(w, s->entity);
     },
     [](P2eWorld* w, P2eScript*) { add(w, Destroyed); }},
    {"spawner", nullptr, nullptr, nullptr,
     [](P2eWorld* w, P2eScript*, const P2eEvent* e) {
         if (e->name == p2e_hash("fire")) add(w, p2e_spawn(w, p2e_hash("bullet")) == P2E_NONE ? Refused : Spawned);
     },
     nullptr},
    {"door", nullptr, nullptr, nullptr,
     [](P2eWorld* w, P2eScript* s, const P2eEvent* e) {
         if (e->name == p2e_hash("go")) p2e_load_scene(w, s->ref);
         if (e->name == p2e_hash("save")) p2e_request_save(w, 1);
         if (e->name == p2e_hash("load")) p2e_request_load(w, 1);
     },
     nullptr},
};
constexpr std::uint32_t tableSize = sizeof table / sizeof table[0];

static p2e::Entity entity2d(p2e::Scene& scene, const char* name, float x, float y, const char* behaviour = nullptr)
{
    p2e::Entity e;
    e.id = p2e::newId();
    e.name = name;
    e.transform2d = p2e::Transform2D{{x, y}};
    if (behaviour) e.script = p2e::Script{behaviour};
    scene.entities.push_back(e);
    return e;
}

// A save store in memory that can be made to fail.
struct Store {
    std::map<std::string, std::vector<std::uint8_t>> files;
    int writeError = 0, readError = 0, keep = -1; // keep: bytes a write really stores
    int writes = 0;

    P2eStorage storage()
    {
        return {this,
                [](void* c, const char* name, void* data, int capacity) {
                    auto* s = static_cast<Store*>(c);
                    if (s->readError) return -s->readError;
                    const auto it = s->files.find(name);
                    if (it == s->files.end()) return 0;
                    const int n = std::min(capacity, static_cast<int>(it->second.size()));
                    std::memcpy(data, it->second.data(), n);
                    return n;
                },
                [](void* c, const char* name, const void* data, int size) {
                    auto* s = static_cast<Store*>(c);
                    if (s->writeError) return -s->writeError;
                    const auto* bytes = static_cast<const std::uint8_t*>(data);
                    s->files[name].assign(bytes, bytes + (s->keep < 0 ? size : std::min(size, s->keep)));
                    s->writes++;
                    return 0;
                }};
    }
};

struct Run {
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld world{};
    P2eGame game{};

    Run(const p2e::CookResult& cooked)
    {
        data = aligned(cooked.pak);
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        start(pak.header->startup_scene);
    }
    std::uint32_t start(std::uint32_t scene)
    {
        const std::size_t need = p2e_world_memory(&pak, scene);
        arena.assign(need / 16, {}); // exact, so the sanitizer sees an overrun
        CHECK(p2e_world_init(&world, &pak, scene, arena.data(), need) == P2E_OK);
        return p2e_world_bind(&world, table, tableSize, &game);
    }
    void steps(int n, std::uint32_t buttons = 0)
    {
        P2eInput input{};
        input.buttons = buttons;
        for (int i = 0; i < n; i++) p2e_world_update(&world, 1.0f / 60.0f, &input);
    }
    int var(int i) const { return game.var[i]; }
    void send(const char* name) { p2e_send(&world, P2E_NONE, p2e_hash(name), 0); }
};

static void run(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "A project with a name longer than the title field");
    p2e::Scene second;
    second.name = "Second";
    entity2d(second, "Counter", 0, 0, "counter");
    p2e::saveScene(project, second, "scenes/second.p2scene");

    p2e::Scene scene;
    scene.fade = 0.5f;
    entity2d(scene, "Counter", 10, 10, "counter");
    p2e::Entity player = entity2d(scene, "Player", 0, 100);
    scene.entities.back().player = p2e::Player{{8, 8}, 200, 0, 0, 0, true};
    entity2d(scene, "Zone", 60, 100, "zone");
    scene.entities.back().trigger = p2e::Trigger{p2e::TriggerKind::Script, {10, 10}};
    entity2d(scene, "Spawner", 0, 0, "spawner");
    for (int i = 0; i < 3; i++) {
        entity2d(scene, "Bullet", 100, 200.0f + i * 20, "bullet");
        scene.entities.back().tag = "bullet";
        scene.entities.back().enabled = false;
        scene.entities.back().script->params[0] = 60;
    }
    entity2d(scene, "Lift", 300, 300);
    scene.entities.back().keyframes = p2e::KeyframeAnimation{false, true, {{0}, {1, {100, 0, 0}, {0, 0, 90}, {2, 2, 2}}}};
    entity2d(scene, "Door", 0, 0, "door");
    scene.entities.back().script->scene = "scenes/second.p2scene";
    entity2d(scene, "Ghost", 0, 0, "nobody");
    entity2d(scene, "Score", 0, 0);
    scene.entities.back().text = p2e::Text{"N={v0} {v63}{v7", 16};

    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty());
    CHECK(cooked.behaviours.count("counter") && cooked.behaviours.count("nobody"));
    CHECK(p2e::sceneToJson(p2e::sceneFromJson(p2e::sceneToJson(scene))) == p2e::sceneToJson(scene));

    Run r(cooked);
    CHECK(std::strlen(r.pak.header->title) == 31);
    CHECK(r.start(r.pak.header->startup_scene) == 1); // "nobody" is not registered
    constexpr std::uint32_t lift = 7, bullet = 4;

    CHECK(r.world.fade == 1.0f);
    r.steps(60);
    CHECK(r.world.fade == 0.0f);
    CHECK(r.var(Starts) == 1 && r.var(Updates) == 60);
    CHECK(r.var(Ticks) >= 9 && r.var(Ticks) <= 10);
    CHECK(r.var(BulletStarts) == 0); // disabled entities do not run

    // Keyframes: finished at the last key, relative to the authored transform.
    r.steps(1); // sixty float steps add up to just under a second
    CHECK(std::fabs(r.world.entities[lift].position[0] - 400) < 0.01f);
    CHECK(std::fabs(r.world.entities[lift].scale[0] - 2) < 0.01f);
    CHECK(!p2e_playing(&r.world, lift));
    p2e_play(&r.world, lift);
    r.steps(30);
    CHECK(std::fabs(r.world.entities[lift].position[0] - 350) < 2.0f);
    CHECK(std::fabs(r.world.entities[lift].rotation[2] - std::sin(0.3927f)) < 0.02f); // about 45 degrees
    p2e_stop(&r.world, lift);
    r.steps(10);
    CHECK(std::fabs(r.world.entities[lift].position[0] - 350) < 2.0f);

    // A pool of three: the fourth request is refused.
    for (int i = 0; i < 4; i++) r.send("fire");
    r.steps(1);
    CHECK(r.var(Spawned) == 3 && r.var(Refused) == 1);
    r.steps(2);
    CHECK(r.var(BulletStarts) == 3);
    CHECK(p2e_enabled(&r.world, bullet) && r.world.entities[bullet].position[0] > 100);
    r.steps(20);
    CHECK(r.var(Destroyed) == 3 && !p2e_enabled(&r.world, bullet));
    r.send("fire"); // reused, with fresh state at the authored place
    r.steps(1);
    CHECK(r.var(Spawned) == 4 && r.world.entities[bullet].position[0] == 100);
    r.steps(1);
    CHECK(r.var(Stale) == 0);
    p2e_despawn(&r.world, bullet);
    p2e_despawn(&r.world, bullet); // a second time does nothing
    CHECK(r.var(Destroyed) == 4);

    // Contact is reported once on entering and once on leaving.
    r.steps(60, P2E_PAD_RIGHT);
    CHECK(r.var(Entered) == 1 && r.var(Left) == 1);

    // Bounded queues count what they drop. A timer that falls due meanwhile waits.
    const int ticks = r.var(Ticks);
    p2e_timer(&r.world, 0, p2e_hash("tick"), 0, 0);
    for (int i = 0; i < 40; i++) r.send("ping");
    CHECK(r.world.dropped_events == 8);
    r.steps(1);
    CHECK(r.var(Pings) == 32 && r.var(Ticks) == ticks);
    r.steps(1);
    CHECK(r.var(Ticks) == ticks + 1);
    for (int i = 0; i < 40; i++) p2e_timer(&r.world, 0, 1000 + i, 5, 0);
    CHECK(r.world.dropped_events == 8 + 8); // 32 slots, all free again

    // Text shows variables.
    Recorder rec;
    r.game.var[0] = -12;
    r.game.var[63] = 345;
    r.world.fade = 0;
    draw(r.world, rec);
    CHECK(rec.sprites == 11); // "N=-12 345{V7" without the space

    // Saving: two files take turns, and a damaged one is stepped over.
    Store store;
    const P2eStorage storage = store.storage();
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &r.game, &r.world.next_scene) == P2E_SAVE_EMPTY);
    r.world.next_scene = P2E_NONE;
    r.game.var[20] = 1;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_OK && store.files.count("slot0a.sav"));
    r.game.var[20] = 2;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_OK && store.files.count("slot0b.sav"));
    r.game.var[20] = 3;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_OK && store.files.size() == 2);
    P2eGame loaded{};
    std::uint32_t at = 0;
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &at) == P2E_SAVE_OK && loaded.var[20] == 3 && at == r.world.scene_entry);
    store.files["slot0a.sav"][40] ^= 1; // the newest
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &at) == P2E_SAVE_OK && loaded.var[20] == 2);
    store.keep = 100; // the card keeps only part of the next write
    r.game.var[20] = 4;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_IO_ERROR);
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &at) == P2E_SAVE_OK && loaded.var[20] == 2);
    store.keep = -1;
    store.writeError = P2E_SAVE_FULL;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_FULL);
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &at) == P2E_SAVE_OK && loaded.var[20] == 2);
    store.writeError = 0;
    store.readError = P2E_SAVE_NO_DEVICE;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_NO_DEVICE);
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &at) == P2E_SAVE_NO_DEVICE);
    CHECK(p2e_save_slot(nullptr, &r.world, 0) == P2E_SAVE_NO_DEVICE);
    store.readError = 0;
    store.files["slot2a.sav"] = {1, 2, 3};
    CHECK(p2e_load_slot(&storage, &r.pak, 2, &loaded, &at) == P2E_SAVE_CORRUPT);
    CHECK(p2e_save_slot(&storage, &r.world, 3) == P2E_SAVE_IO_ERROR);
    {
        P2eSaveFile file;
        std::memcpy(&file, store.files["slot0b.sav"].data(), sizeof file);
        CHECK(p2e_save_valid(&file, sizeof file, r.pak.header->game_id));
        CHECK(!p2e_save_valid(&file, sizeof file, r.pak.header->game_id + 1)); // another game's
    }

    // Through scripts: change scene with a fade, save there, load back into it.
    r.start(r.pak.header->startup_scene);
    r.steps(60);
    r.send("go");
    r.steps(1);
    CHECK(r.world.pending_scene != P2E_NONE && r.world.next_scene == P2E_NONE);
    const int before = r.var(Updates);
    r.steps(31);
    CHECK(r.world.next_scene != P2E_NONE && r.world.fade == 1.0f && r.var(Updates) == before);
    const std::uint32_t secondEntry = r.world.next_scene;
    r.game.var[20] = 77;
    r.start(secondEntry);
    CHECK(r.world.scene_entry == secondEntry && r.var(20) == 77); // variables outlive scenes
    CHECK(p2e_save_slot(&storage, &r.world, 1) == P2E_SAVE_OK);
    r.start(r.pak.header->startup_scene);
    r.game.var[20] = 0;
    r.send("load");
    r.steps(1);
    p2e_save_service(&r.world, &storage);
    CHECK(r.game.status == P2E_SAVE_OK && r.world.next_scene == secondEntry && r.var(20) == 77);
    r.start(r.pak.header->startup_scene);
    const int writes = store.writes;
    for (int i = 0; i < 5; i++) { // asking every step writes once a second
        r.send("save");
        r.steps(1);
        p2e_save_service(&r.world, &storage);
    }
    CHECK(store.writes == writes + 1);

    // Mistakes in the document are reported.
    const auto rejected = [&](auto&& change) {
        p2e::Scene bad = scene;
        change(bad);
        try {
            p2e::cook(project, bad);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    CHECK(rejected([](p2e::Scene& s) { s.entities[0].script->behaviour.clear(); }));
    CHECK(rejected([](p2e::Scene& s) { s.entities[0].script->target = 12345; }));
    CHECK(rejected([](p2e::Scene& s) { s.entities[1].keyframes = p2e::KeyframeAnimation{true, true, {{0}}}; }));
    CHECK(rejected([](p2e::Scene& s) { s.entities[7].keyframes->keys[0].time = 0.5f; }));
    CHECK(rejected([](p2e::Scene& s) { s.entities[7].keyframes->keys.push_back({0.5f}); }));
    CHECK(rejected([](p2e::Scene& s) { s.fade = 60; }));

    boundBehaviours = table;
    boundCount = tableSize;
    fuzz(cooked.pak, 20000);
    boundBehaviours = nullptr;
}

} // namespace play

// --- The gameplay sample, with the behaviours it ships --------------------------
namespace sample {

struct Play {
    p2e::Project project;
    p2e::CookResult cooked;
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld world{};
    P2eGame game{};
    play::Store store;
    P2eStorage storage{};
    p2e::Scene document; // of the loaded scene
    std::vector<p2e::Id> ids;

    explicit Play(const fs::path& dir) : project(p2e::createGameplayProject(dir, "Lantern Keeper"))
    {
        cooked = p2e::cook(project, p2e::loadScene(project));
        CHECK(cooked.blockers.empty() && cooked.warnings.empty());
        data = aligned(cooked.pak);
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        arena.resize(p2e_pak_world_memory(&pak) / 16 + 1);
        storage = store.storage();
        start(pak.header->startup_scene);
    }
    void start(std::uint32_t entry)
    {
        CHECK(p2e_world_init(&world, &pak, entry, arena.data(), arena.size() * 16) == P2E_OK);
        CHECK(p2e_world_bind(&world, p2e_behaviours, p2e_behaviour_count, &game) == 0);
        for (const auto& scene : cooked.scenes)
            if (scene.entry == entry) {
                document = p2e::loadScene(project, scene.path);
                ids = scene.entities;
            }
    }
    // One step as a platform runs it, following scene changes.
    void step(std::uint32_t buttons = 0)
    {
        P2eInput input{};
        input.buttons = buttons;
        p2e_world_update(&world, 1.0f / 60.0f, &input);
        p2e_save_service(&world, &storage);
        world.sound_count = 0;
        if (world.next_scene != P2E_NONE) start(world.next_scene);
    }
    void steps(int n, std::uint32_t buttons = 0)
    {
        for (int i = 0; i < n; i++) step(buttons);
    }
    std::uint32_t at(const char* name) const
    {
        for (std::size_t i = 0; i < ids.size(); i++)
            if (document.find(ids[i])->name == name) return static_cast<std::uint32_t>(i);
        CHECK(!"no such entity");
        return 0;
    }
    // Puts the player on an entity and steps once.
    void visit(const char* name)
    {
        float to[3];
        p2e_world_position(&world, at(name), to);
        float* player = p2e_position(&world, p2e_player(&world));
        player[0] = to[0];
        player[1] = to[1];
        step();
    }
    void leave()
    {
        float* player = p2e_position(&world, p2e_player(&world));
        player[0] = 112;
        player[1] = 304;
        step();
    }
    bool shown(const char* name) const { return p2e_enabled(&world, at(name)); }
    int flies() const
    {
        int n = 0;
        for (std::uint32_t e = P2E_NONE; (e = p2e_find(&world, p2e_hash("firefly"), e)) != P2E_NONE;) n += p2e_enabled(&world, e);
        return n;
    }
};

// Every goal can be walked to from the start.
static void reachable(const p2e::Scene& scene)
{
    const p2e::Tilemap* map = nullptr;
    const p2e::Entity* player = nullptr;
    for (const auto& e : scene.entities) {
        if (e.tilemap) map = &*e.tilemap;
        if (e.player) player = &e;
    }
    CHECK(map && player);
    const auto cell = [](float v) { return static_cast<int>(v / 32); };
    std::vector<int> seen(static_cast<std::size_t>(map->width * map->height), 0), queue;
    const auto visit = [&](int x, int y) {
        const std::uint16_t tile = map->cell(x, y);
        if (x < 0 || y < 0 || x >= map->width || y >= map->height || seen[static_cast<std::size_t>(y * map->width + x)] ||
            (tile && (map->flags[tile - 1] & P2E_TILE_SOLID)))
            return;
        seen[static_cast<std::size_t>(y * map->width + x)] = 1;
        queue.push_back(y * map->width + x);
    };
    visit(cell(player->transform2d->position[0]), cell(player->transform2d->position[1]));
    for (std::size_t i = 0; i < queue.size(); i++) {
        const int x = queue[i] % map->width, y = queue[i] / map->width;
        visit(x + 1, y);
        visit(x - 1, y);
        visit(x, y + 1);
        visit(x, y - 1);
    }
    for (const char* goal : {"Lantern 1", "Lantern 2", "Lantern 3", "Well", "Exit"}) {
        const p2e::Entity* target = nullptr;
        for (const auto& e : scene.entities)
            if (e.name == goal) target = &e;
        CHECK(target);
        // Lanterns sit a little above the tile they stand on.
        const int x = cell(target->transform2d->position[0]), y = cell(target->transform2d->position[1] + 16);
        CHECK(seen[static_cast<std::size_t>(y * map->width + x)] || seen[static_cast<std::size_t>((y - 1) * map->width + x)]);
    }
}

static void run(const fs::path& dir)
{
    Play game(dir);
    const std::uint32_t title = game.world.scene_entry;

    // Continue with nothing saved says so.
    game.steps(30);
    CHECK(!game.shown("No save"));
    game.step(P2E_PAD_SQUARE);
    game.steps(2);
    CHECK(game.shown("No save") && game.world.scene_entry == title);
    game.steps(120);
    CHECK(!game.shown("No save"));

    game.step(P2E_PAD_CROSS);
    game.steps(40, P2E_PAD_CROSS); // held across the fade
    const std::uint32_t garden = game.world.scene_entry;
    CHECK(garden != title);
    reachable(game.document);

    // Fireflies come and go from a pool of ten.
    game.steps(120);
    CHECK(game.flies() > 0 && game.flies() <= 10);
    float wisp[3], later[3];
    p2e_world_position(&game.world, game.at("Wisp 1"), wisp);
    game.steps(30);
    p2e_world_position(&game.world, game.at("Wisp 1"), later);
    CHECK(wisp[0] != later[0] || wisp[1] != later[1]);

    // The exit refuses until the lanterns are lit.
    game.visit("Exit");
    game.step();
    CHECK(game.shown("Hint") && game.world.scene_entry == garden && game.world.pending_scene == P2E_NONE);
    game.leave();

    game.visit("Lantern 1");
    game.leave();
    game.visit("Lantern 1"); // lighting it again counts once
    game.leave();
    CHECK(game.game.var[0] == 1);
    game.visit("Well");
    game.step();
    CHECK(game.game.status == P2E_SAVE_OK && game.shown("Saved") && game.store.writes == 1);
    game.leave();
    CHECK(p2e_position(&game.world, p2e_player(&game.world))[0] == 112);
    game.visit("Lantern 2");
    const float bars = p2e_position(&game.world, game.at("Gate"))[1];
    game.visit("Lantern 3");
    CHECK(game.game.var[0] == 3);
    game.leave();
    game.steps(90);
    CHECK(p2e_position(&game.world, game.at("Gate"))[1] < bars - 50);
    CHECK(!game.shown("Saved"));

    game.visit("Exit");
    game.steps(40);
    CHECK(game.world.scene_entry == title && game.game.var[1] == 1);

    // Continue resumes the garden as it was saved: one lantern lit.
    game.steps(10);
    game.step(P2E_PAD_SQUARE);
    game.steps(5);
    CHECK(game.world.scene_entry == garden && game.game.var[0] == 1);
    CHECK(game.world.clips[game.at("Lantern 1")] != game.world.clips[game.at("Lantern 2")]);
}

// Prefabs: instances keep their identity when the prefab changes.
static void prefabs(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Prefabs");
    p2e::Scene scene;
    p2e::Entity root, child, plate;
    root.id = p2e::newId();
    root.name = "Trap";
    root.transform2d = p2e::Transform2D{{10, 20}};
    root.script = p2e::Script{"spikes"};
    child.id = p2e::newId();
    child.parent = root.id;
    child.name = "Spikes";
    child.transform2d = p2e::Transform2D{{0, 8}};
    child.mover = p2e::Mover{};
    child.mover->triggered = true;
    plate.id = p2e::newId();
    plate.parent = root.id;
    plate.name = "Plate";
    plate.transform2d = p2e::Transform2D{};
    plate.trigger = p2e::Trigger{p2e::TriggerKind::Switch};
    plate.trigger->target = child.id;
    scene.entities = {root, child, plate};
    const std::string path = p2e::savePrefab(project, scene, root.id, "trap");
    CHECK(path == "prefabs/trap.p2prefab" && p2e::prefabFiles(project) == std::vector<std::string>{path});

    p2e::Scene level;
    const p2e::Id first = p2e::instantiatePrefab(level, p2e::loadPrefab(project, path), path, 0);
    const p2e::Id second = p2e::instantiatePrefab(level, p2e::loadPrefab(project, path), path, 0);
    CHECK(first != second && level.entities.size() == 6);
    const auto part = [&](p2e::Id instance, const char* name) -> p2e::Entity* {
        for (auto& e : level.entities)
            if (e.parent == instance && e.name == name) return &e;
        return nullptr;
    };
    CHECK(part(first, "Plate") && part(second, "Plate"));
    CHECK(part(first, "Plate")->trigger->target == part(first, "Spikes")->id); // references stay inside
    CHECK(part(second, "Plate")->trigger->target == part(second, "Spikes")->id);
    CHECK(p2e::cook(project, level).blockers.empty());

    level.find(second)->name = "Far trap";
    level.find(second)->transform2d->position = {300, 40};
    level.find(second)->script->params[0] = 7;
    const p2e::Id spikes = part(second, "Spikes")->id;
    p2e::Entity mine; // added by hand under an instance
    mine.id = p2e::newId();
    mine.parent = spikes;
    mine.name = "Mine";
    level.entities.push_back(mine);

    scene.entities[0].transform2d->position = {999, 999};
    scene.entities[1].transform2d->position = {0, 16};
    scene.entities.pop_back(); // the plate goes
    p2e::savePrefab(project, scene, root.id, "trap");
    CHECK(p2e::updateInstances(level, p2e::loadPrefab(project, path), path) == 2);
    CHECK(level.entities.size() == 5 && !part(first, "Plate") && !part(second, "Plate"));
    CHECK(level.find(second)->name == "Far trap" && level.find(second)->transform2d->position[0] == 300);
    CHECK(level.find(second)->script->params[0] == 7);
    CHECK(part(second, "Spikes") && part(second, "Spikes")->id == spikes);
    CHECK(part(second, "Spikes")->transform2d->position[1] == 16);
    CHECK(level.find(mine.id) && level.find(mine.id)->parent == spikes);
    CHECK(p2e::sceneToJson(p2e::sceneFromJson(p2e::sceneToJson(level))) == p2e::sceneToJson(level));

    bool refused = false;
    try { p2e::savePrefab(project, scene, root.id, "../outside"); } catch (const std::exception&) { refused = true; }
    CHECK(refused);
    refused = false;
    try { p2e::loadPrefab(project, "../outside.p2prefab"); } catch (const std::exception&) { refused = true; }
    CHECK(refused);
}

} // namespace sample

static const p2e::Diagnostic* find(const p2e::BudgetReport& r, p2e::Severity severity, const char* part)
{
    for (const auto& d : r.diagnostics)
        if (d.severity == severity && d.text.find(part) != std::string::npos) return &d;
    return nullptr;
}

static void budgets(const fs::path& dir)
{
    p2e::Project project = p2e::createBenchmarkProject(dir, "Bench");
    const auto analyze = [&](const char* scene) {
        const std::string path = std::string("scenes/") + scene + ".p2scene";
        const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project, path), nullptr, path);
        CHECK(cooked.blockers.empty());
        return p2e::analyzeBudget(project, cooked);
    };
    // Every benchmark fits the console.
    for (const std::string& path : project.sceneFiles()) {
        const std::string name = path.substr(7, path.size() - 15);
        CHECK(analyze(name.c_str()).fits());
    }

    const p2e::BudgetReport heavy = analyze("03_triangles_23k");
    CHECK(heavy.scenes.size() == 1 && heavy.scenes[0].visibleTriangles == 23040);
    const p2e::Diagnostic* over = find(heavy, p2e::Severity::Warning, "triangles in view");
    CHECK(over && over->entity && p2e::loadScene(project, over->scene).find(over->entity)->mesh);

    const p2e::BudgetReport fill = analyze("05_fill");
    CHECK(fill.scenes[0].overdraw > 11.9f && fill.scenes[0].overdraw < 12.1f);
    CHECK(find(fill, p2e::Severity::Warning, "GS fill"));

    // The same pictures, indexed, take about half the pages and are not flagged.
    const p2e::BudgetReport full = analyze("07_textures_ct32"), indexed = analyze("08_textures_indexed");
    CHECK(full.textureBytes + full.clutBytes > indexed.textureBytes + indexed.clutBytes);
    CHECK(indexed.clutBytes > 0);
    CHECK(find(full, p2e::Severity::Advice, "without changing a pixel"));
    CHECK(!find(indexed, p2e::Severity::Advice, "without changing a pixel"));
    CHECK(full.scenes[0].textureSwitches >= 256);

    // Targets are saved with the project and change what is reported.
    project.budget = p2e::budgetPreset("large3d");
    project.budget.sceneTriangles = 100;
    p2e::saveProject(project);
    const p2e::Project loaded = p2e::loadProject(dir / "project.p2proj");
    CHECK(loaded.budget.name == "large3d" && loaded.budget.sceneTriangles == 100 && loaded.budget.targetFps == 30);
    CHECK(find(analyze("02_triangles_8k"), p2e::Severity::Warning, "over the target of 100"));

    // Two 512x512 full-colour textures cannot both stay in GS memory.
    p2e::Scene scene = p2e::loadScene(project, "scenes/01_baseline.p2scene");
    for (int n = 0; n < 2; n++) {
        std::string big(18 + 512 * 512 * 4, static_cast<char>(n + 1));
        const char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 32, 0x28};
        std::memcpy(big.data(), header, sizeof header);
        p2e::writeFileAtomic(dir / "big.tga", big);
        const p2e::Id id = project.importAsset(dir / "big.tga");
        p2e::Entity extra;
        extra.id = p2e::newId();
        extra.name = "Big";
        extra.transform3d = p2e::Transform3D{};
        extra.mesh = p2e::MeshRenderer{p2e::kBuiltinCube, id, {255, 255, 255, 255}};
        scene.entities.push_back(extra);
    }
    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(!cooked.blockers.empty());
    const p2e::BudgetReport too = p2e::analyzeBudget(project, cooked);
    CHECK(!too.fits() && !too.diagnostics.empty() && too.diagnostics[0].severity == p2e::Severity::Error && too.diagnostics[0].asset);
}

static void telemetry(const fs::path& dir)
{
    p2e::Capture c;
    c.feed("[   1.0] P2E build abc123");
    c.feed("[   2.0] P2E mem image=100 heap_high=2172/524288 stack_used=5104/131072\r");
    c.feed("P2E perf v=1 frame=60 scene=0 frames=60 frame_avg_us=16684 work_avg_us=5000 junk=x later=7");
    c.feed("P2E perf v=2 frame=120");          // a newer format is not guessed at
    c.feed("P2E perf v=1 frames=60");          // no frame number
    c.feed("something else entirely");
    c.feed("P2E ERROR out of cheese\n");
    CHECK(c.build == "abc123" && c.error == "out of cheese");
    CHECK(c.memory.get("heap_high") == 2172u && c.memory.get("heap_high_limit") == 524288u && c.memory.get("image") == 100u);
    CHECK(c.perf.size() == 1 && c.perf[0].get("frame_avg_us") == 16684u && c.perf[0].get("later") == 7u);
    CHECK(!c.perf[0].get("junk") && !c.perf[0].get("vsync_us"));
    for (std::size_t i = 0; i < p2e::Capture::kMaxSamples + 5; i++) c.feed("P2E perf v=1 frame=" + std::to_string(i));
    CHECK(c.perf.size() == p2e::Capture::kMaxSamples && c.dropped == 6);

    // Measured trouble is reported per scene, against the profile's frame rate.
    p2e::CookResult cooked;
    cooked.scenes = {{0, "scenes/a.p2scene", {}}, {3, "scenes/b.p2scene", {}}};
    p2e::Capture slow;
    slow.feed("P2E perf v=1 frame=60 scene=0 late=0 work_p95_us=5000");
    slow.feed("P2E perf v=1 frame=120 scene=3 late=2 work_p95_us=21000");
    const auto measured = p2e::checkMeasured(p2e::budgetPreset("balanced3d"), slow, cooked);
    CHECK(measured.size() == 1 && measured[0].scene == "scenes/b.p2scene" && measured[0].text.find("21.0 ms") != std::string::npos);
    CHECK(p2e::checkMeasured(p2e::budgetPreset("large3d"), slow, cooked).size() == 1); // 30 FPS: still late twice

    // Following a log: partial lines wait, and a rewritten file starts over.
    const fs::path log = dir / "emulog.txt";
    p2e::Capture live;
    p2e::LogTail tail;
    tail.open(log, fs::file_time_type::min());
    tail.poll(live);
    CHECK(live.perf.empty());
    p2e::writeFileAtomic(log, "P2E perf v=1 frame=60\nP2E perf v=1 fra");
    tail.poll(live);
    CHECK(live.perf.size() == 1);
    p2e::writeFileAtomic(log, "P2E perf v=1 frame=60\nP2E perf v=1 frame=120\n");
    tail.poll(live);
    CHECK(live.perf.size() == 2);
    p2e::writeFileAtomic(log, "P2E perf v=1 frame=7\n");
    tail.poll(live);
    CHECK(live.perf.size() == 1 && live.perf[0].get("frame") == 7u);
    // A log from before the launch belongs to another run.
    p2e::Capture stale;
    tail.open(log, fs::file_time_type::clock::now() + std::chrono::hours(1));
    tail.poll(stale);
    CHECK(stale.perf.empty());

    // A minimal 32-bit MIPS ELF with .text, .data and .bss section headers.
    std::string elf(52 + 4 * 40, '\0');
    const auto put = [&](std::size_t at, std::uint32_t v, int width) {
        for (int i = 0; i < width; i++) elf[at + i] = static_cast<char>(v >> (8 * i));
    };
    std::memcpy(elf.data(), "\x7f" "ELF\x01\x01\x01", 7);
    put(18, 8, 2);
    put(32, 52, 4);
    put(46, 40, 2);
    put(48, 4, 2);
    const std::uint32_t sections[3][3] = {{1, 6, 1000}, {1, 3, 200}, {8, 3, 3000}}; // type, flags, size
    for (int i = 0; i < 3; i++) {
        const std::size_t at = 52 + (i + 1) * 40;
        put(at + 4, sections[i][0], 4);
        put(at + 8, sections[i][1], 4);
        put(at + 20, sections[i][2], 4);
    }
    const auto footprint = p2e::elfFootprint(elf);
    CHECK(footprint && footprint->text == 1000 && footprint->data == 200 && footprint->bss == 3000);
    CHECK(!p2e::elfFootprint("not an elf") && !p2e::elfFootprint(elf.substr(0, 100)));
    std::size_t total = 0;
    for (const auto& e : p2e::eeLayout(footprint)) total += e.bytes;
    CHECK(total == p2e::kEeBytes);
    CHECK(!p2e::checkEeReserve(p2e::budgetPreset("2d"), *footprint));
    CHECK(p2e::checkEeReserve(p2e::budgetPreset("2d"), {0, 0, 31u * 1024 * 1024}));
}

// Milestone 8: culling, cached transforms, levels of detail and streaming.
namespace scale {

struct Drawn {
    std::vector<std::pair<std::uint32_t, const P2eMat4*>> meshes; // mesh entry, world matrix
};

static Drawn drawAll(const P2eWorld& world)
{
    Drawn out;
    P2eRenderer r{};
    r.ctx = &out;
    r.set_view = [](void*, const P2eView*) {};
    r.draw_mesh = [](void* c, const P2eMeshDraw* m) { static_cast<Drawn*>(c)->meshes.emplace_back(m->mesh, m->world); };
    r.draw_quads = [](void*, std::uint32_t, const P2eQuad*, std::uint32_t, const std::uint8_t*) {};
    r.draw_sprite = [](void*, const P2eSpriteDraw*) {};
    p2e_world_draw(&world, &r);
    std::sort(out.meshes.begin(), out.meshes.end());
    return out;
}

static const P2eMeshInstance* instances(const P2eWorld& w)
{
    return reinterpret_cast<const P2eMeshInstance*>(reinterpret_cast<const std::uint8_t*>(w.scene) + w.scene->section[P2E_SEC_MESH].offset);
}

// What the draw should produce: every instance tested on its own.
static Drawn reference(const P2eWorld& w, const P2eView& view)
{
    Drawn out;
    const float* v = view.view.m;
    const float tanY = std::tan(view.fov_y * 0.5f), tanX = tanY * (4.0f / 3.0f);
    const auto* lods = reinterpret_cast<const P2eLod*>(reinterpret_cast<const std::uint8_t*>(w.scene) + w.scene->section[P2E_SEC_LOD].offset);
    for (std::uint32_t i = 0; i < w.scene->section[P2E_SEC_MESH].count; i++) {
        const P2eMeshInstance& m = instances(w)[i];
        if (!w.visible[m.entity]) continue;
        const float* s = w.spheres + 4u * i;
        float in[3], d2 = 0;
        for (int k = 0; k < 3; k++) {
            in[k] = v[k] * s[0] + v[4 + k] * s[1] + v[8 + k] * s[2] + v[12 + k];
            d2 += in[k] * in[k];
        }
        const float depth = -in[2], radius = s[3];
        if (depth + radius < view.near_z || depth - radius > view.far_z) continue;
        if (std::fabs(in[0]) - depth * tanX > radius * std::sqrt(1 + tanX * tanX)) continue;
        if (std::fabs(in[1]) - depth * tanY > radius * std::sqrt(1 + tanY * tanY)) continue;
        std::uint32_t mesh = m.mesh;
        if (m.lod != P2E_NONE) {
            const P2eLod& l = lods[m.lod];
            if (l.cull_distance > 0 && d2 > l.cull_distance * l.cull_distance) continue;
            for (std::uint32_t k = 0; k < P2E_LOD_LEVELS; k++)
                if (l.mesh[k] != P2E_NONE && d2 >= l.distance[k] * l.distance[k]) mesh = l.mesh[k];
        }
        out.meshes.emplace_back(mesh, &w.matrices[m.entity]);
    }
    std::sort(out.meshes.begin(), out.meshes.end());
    return out;
}

// Cached matrices equal ones computed from nothing.
static bool transformsCurrent(const P2eWorld& w)
{
    const std::uint32_t n = w.scene->section[P2E_SEC_ENTITY].count;
    std::vector<P2eMat4> expected(n);
    std::vector<std::uint8_t> visible(n);
    for (std::uint32_t i = 0; i < n; i++) {
        const P2eEntity& e = w.entities[i];
        p2e_mat4_from_trs(&expected[i], e.position, e.rotation, e.scale);
        visible[i] = (e.flags & P2E_ENTITY_ENABLED) != 0;
        if (e.parent >= 0) {
            p2e_mat4_mul(&expected[i], &expected[e.parent], &expected[i]);
            visible[i] &= visible[e.parent];
        }
        if (std::memcmp(&expected[i], &w.matrices[i], sizeof expected[i]) != 0 || visible[i] != w.visible[i]) return false;
    }
    return true;
}

// Every vertex of every level lies in its cached sphere, and every sphere in its cluster's box.
static bool boundsHold(const P2eWorld& w)
{
    const auto* base = reinterpret_cast<const std::uint8_t*>(w.scene);
    const auto* lods = reinterpret_cast<const P2eLod*>(base + w.scene->section[P2E_SEC_LOD].offset);
    const auto* clusters = reinterpret_cast<const P2eCluster*>(base + w.scene->section[P2E_SEC_CLUSTER].offset);
    for (std::uint32_t c = 0; c < w.scene->section[P2E_SEC_CLUSTER].count; c++) {
        const float* box = w.cluster_boxes + 6u * c;
        for (std::uint32_t i = clusters[c].first; i < clusters[c].first + clusters[c].count; i++) {
            const float* s = w.spheres + 4u * i;
            for (int k = 0; k < 3; k++)
                if (s[k] - s[3] < box[k] - 1e-3f || s[k] + s[3] > box[3 + k] + 1e-3f) return false;
            const P2eMeshInstance& m = instances(w)[i];
            std::uint32_t meshes[1 + P2E_LOD_LEVELS] = {m.mesh, P2E_NONE, P2E_NONE};
            if (m.lod != P2E_NONE)
                for (std::uint32_t l = 0; l < P2E_LOD_LEVELS; l++) meshes[1 + l] = lods[m.lod].mesh[l];
            const float* matrix = w.matrices[m.entity].m;
            for (const std::uint32_t mesh : meshes) {
                if (mesh == P2E_NONE) continue;
                const auto* h = static_cast<const P2eMeshHeader*>(p2e_pak_blob(w.pak, mesh));
                const auto* v = reinterpret_cast<const float*>(reinterpret_cast<const std::uint8_t*>(h) + h->position_offset);
                for (std::uint32_t n = 0; n < h->vertex_count; n++, v += 4) {
                    float d2 = 0;
                    for (int k = 0; k < 3; k++) {
                        const float at = matrix[k] * v[0] + matrix[4 + k] * v[1] + matrix[8 + k] * v[2] + matrix[12 + k];
                        d2 += (at - s[k]) * (at - s[k]);
                    }
                    if (std::sqrt(d2) > s[3] * 1.001f + 1e-3f) return false;
                }
            }
        }
    }
    return true;
}

static void run(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Scale");
    p2e::Scene scene = p2e::loadScene(project);
    const p2e::Id cube = p2e::kBuiltinCube;
    p2e::writeFileAtomic(dir / "tri.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    p2e::writeFileAtomic(dir / "quad.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n");
    const p2e::Id tri = project.importAsset(dir / "tri.obj"), quad = project.importAsset(dir / "quad.obj");

    std::mt19937 rng(7);
    std::uniform_real_distribution<float> place(-40, 40), size(0.2f, 1.5f);
    std::vector<p2e::Id> movable;
    for (int i = 0; i < 600; i++) {
        p2e::Entity e;
        e.id = p2e::newId();
        e.name = "Prop " + std::to_string(i);
        p2e::Transform3D t;
        t.position = {place(rng), place(rng) * 0.25f, place(rng)};
        const float k = size(rng);
        t.scale = {k, k, k};
        e.transform3d = t;
        p2e::MeshRenderer m{cube, p2e::kBuiltinChecker, {255, 255, 255, 255}};
        if (i % 3 == 0) {
            m.lods = {{{quad, 12}, {tri, 25}}};
            m.cullDistance = i % 6 == 0 ? 45.0f : 0.0f;
        }
        if (i % 11 == 0) m.blend = p2e::Blend::Alpha;
        e.mesh = m;
        if (i % 7 == 0) e.spin = p2e::Spin{};
        if (i % 13 == 0) e.mover = p2e::Mover{{20, 0, 0}, 1.0f, false};
        e.enabled = i % 17 != 0;
        if (i % 29 == 1 && !movable.empty()) e.parent = movable.back();
        movable.push_back(e.id);
        scene.entities.push_back(e);
    }
    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty());
    CHECK(p2e::sceneToJson(p2e::sceneFromJson(p2e::sceneToJson(scene))) == p2e::sceneToJson(scene));
    auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    std::vector<Block> arena(p2e_world_memory(&pak, 0) / 16 + 1);
    P2eWorld w;
    CHECK(p2e_world_init(&w, &pak, 0, arena.data(), arena.size() * 16) == P2E_OK);
    CHECK(w.scene->section[P2E_SEC_CLUSTER].count > 8 && w.scene->section[P2E_SEC_LOD].count >= 200);

    // Any view, while things move: clusters and caches change nothing that is seen.
    std::uniform_real_distribution<float> look(-3.14f, 3.14f), tilt(-0.6f, 0.6f);
    int drawn = 0, coarse = 0;
    for (int step = 0; step < 200; step++) {
        const P2eInput input{};
        p2e_world_update(&w, 1.0f / 60.0f, &input);
        if (step % 5 == 0) { // as a script would: move, disable and enable behind the runtime's back
            const std::uint32_t n = w.scene->section[P2E_SEC_ENTITY].count;
            for (int k = 0; k < 8; k++) {
                P2eEntity& e = w.entities[rng() % n];
                if (k < 6) e.position[k % 3] += place(rng) * 0.3f;
                else e.flags ^= P2E_ENTITY_ENABLED;
            }
            p2e_world_update(&w, 1.0f / 60.0f, &input);
        }
        CHECK(transformsCurrent(w));
        if (step % 20 == 0) CHECK(boundsHold(w));
        P2eMat4 eye;
        const float at[3] = {place(rng), place(rng) * 0.2f, place(rng)}, one[3] = {1, 1, 1};
        float q[4] = {0, std::sin(look(rng) * 0.5f), 0, 0};
        q[3] = std::sqrt(std::max(0.0f, 1.0f - q[1] * q[1]));
        p2e_mat4_from_trs(&eye, at, q, one);
        P2eView view{};
        CHECK(p2e_mat4_inverse_affine(&view.view, &eye));
        view.fov_y = 1.0f + tilt(rng) * 0.3f;
        view.near_z = 0.2f;
        view.far_z = 60;
        view.environment = p2e_scene_environment(w.scene);
        w.view_override = &view;
        const Drawn got = drawAll(w), want = reference(w, view);
        CHECK(got.meshes == want.meshes);
        drawn += static_cast<int>(got.meshes.size());
        for (const auto& m : got.meshes)
            if (pak.entries[m.first].size < 400) coarse++; // the triangle or quad
    }
    CHECK(drawn > 2000 && coarse > 200);
}

static void streaming(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Stream");
    p2e::Scene first = p2e::loadScene(project);
    p2e::writeFileAtomic(dir / "quad.obj", "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n");
    p2e::writeFileAtomic(dir / "tri.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    const p2e::Id quad = project.importAsset(dir / "quad.obj"), tri = project.importAsset(dir / "tri.obj");
    // Twelve seconds of 44.1 kHz mono: about 300 KiB of ADPCM.
    const std::uint32_t samples = 44100 * 12, bytes = samples * 2;
    std::string wav = "RIFF....WAVEfmt ";
    const auto u32 = [&](std::uint32_t v) { wav.append(reinterpret_cast<const char*>(&v), 4); };
    const auto u16 = [&](std::uint16_t v) { wav.append(reinterpret_cast<const char*>(&v), 2); };
    u32(16); u16(1); u16(1); u32(44100); u32(88200); u16(2); u16(16);
    wav += "data";
    u32(bytes);
    for (std::uint32_t i = 0; i < samples; i++) u16(static_cast<std::uint16_t>((i % 100) * 200));
    const std::uint32_t riff = static_cast<std::uint32_t>(wav.size() - 8);
    std::memcpy(wav.data() + 4, &riff, 4);
    p2e::writeFileAtomic(dir / "long.wav", wav);
    const p2e::Id music = project.importAsset(dir / "long.wav");

    const auto add = [&](p2e::Scene& s, p2e::Id mesh) {
        p2e::Entity e;
        e.id = p2e::newId();
        e.name = "Own";
        e.transform3d = p2e::Transform3D{};
        e.mesh = p2e::MeshRenderer{mesh, p2e::kBuiltinChecker, {255, 255, 255, 255}};
        s.entities.push_back(e);
    };
    p2e::Scene second = first;
    second.name = "Second";
    add(first, quad);
    add(second, tri);
    second.music = music;
    p2e::Entity door;
    door.id = p2e::newId();
    door.name = "Door";
    door.transform3d = p2e::Transform3D{};
    door.trigger = p2e::Trigger{p2e::TriggerKind::Goal};
    door.trigger->scene = "scenes/second.p2scene";
    first.entities.push_back(door);
    p2e::saveScene(project, second, "scenes/second.p2scene");

    const p2e::CookResult cooked = p2e::cook(project, first);
    CHECK(cooked.blockers.empty() && cooked.scenes.size() == 2);
    CHECK(cooked.streamedBytes > P2E_STREAM_SOUND_BYTES && cooked.soundBytes == 0);
    CHECK(cooked.largestGroupBytes > 0 && cooked.residentBytes < cooked.pak.size() - cooked.streamedBytes);
    const auto* header = reinterpret_cast<const P2ePakHeader*>(cooked.pak.data());
    CHECK(header->resident_size == cooked.residentBytes && header->resident_size % P2E_STREAM_ALIGN == 0);

    // The console's way: the resident part first, then one group at a time.
    auto resident = aligned({cooked.pak.begin(), cooked.pak.begin() + header->resident_size});
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, resident.data(), header->resident_size) == P2E_OK);
    std::vector<Block> arena(p2e_pak_world_memory(&pak) / 16 + 1);
    const std::uint32_t entries[2] = {cooked.scenes[0].entry, cooked.scenes[1].entry};
    std::vector<Block> group[2];
    std::uint32_t offset[2], size[2];
    for (int i = 0; i < 2; i++) {
        p2e_pak_scene_group(&pak, entries[i], &offset[i], &size[i]);
        CHECK(size[i] > 0 && offset[i] >= header->resident_size && offset[i] % P2E_STREAM_ALIGN == 0);
        group[i] = aligned({cooked.pak.begin() + offset[i], cooked.pak.begin() + offset[i] + size[i]});
    }
    CHECK(offset[0] != offset[1]);
    P2eWorld w;
    CHECK(p2e_world_init(&w, &pak, entries[0], arena.data(), arena.size() * 16) == P2E_ERR_NOT_LOADED);
    for (int i : {0, 1, 0}) {
        CHECK(p2e_pak_load_group(&pak, entries[i], group[i].data()) == P2E_OK);
        CHECK(p2e_world_init(&w, &pak, entries[i], arena.data(), arena.size() * 16) == P2E_OK);
        const Drawn drawn = drawAll(w);
        CHECK(drawn.meshes.size() == 2); // the shared cube and the scene's own
        std::uint8_t used[P2E_MAX_ASSETS];
        p2e_pak_scene_textures(&pak, entries[i], used);
        const P2eMeshInstance* mesh = instances(w);
        for (std::uint32_t m = 0; m < w.scene->section[P2E_SEC_MESH].count; m++) CHECK(mesh[m].texture == P2E_NONE || used[mesh[m].texture]);
        std::size_t textures = 0;
        for (std::uint32_t e = 0; e < header->asset_count; e++) {
            if (!used[e]) continue;
            textures++;
            CHECK(pak.entries[e].type == P2E_ASSET_TEXTURE && p2e_pak_blob(&pak, e));
        }
        CHECK(textures > 0);
        CHECK(p2e_world_init(&w, &pak, entries[1 - i], arena.data(), arena.size() * 16) == P2E_ERR_NOT_LOADED);
    }
    // A damaged group is refused and leaves nothing loaded.
    auto broken = group[1];
    std::memset(broken.data(), 0xFF, 64);
    CHECK(p2e_pak_load_group(&pak, entries[1], broken.data()) != P2E_OK && !pak.group);

    int streamed = 0;
    for (std::uint32_t i = 0; i < header->asset_count; i++) {
        if (pak.entries[i].type != P2E_ASSET_SOUND) continue;
        const auto* sound = static_cast<const P2eSoundHeader*>(p2e_pak_blob(&pak, i));
        if (!sound->stream_offset) continue;
        streamed++;
        CHECK(sound->loop == 1 && sound->stream_offset >= header->resident_size &&
              sound->stream_offset + sound->data_size <= cooked.pak.size());
    }
    CHECK(streamed == 1);
    const p2e::BudgetReport report = p2e::analyzeBudget(project, cooked);
    CHECK(report.fits() && report.streamedBytes == cooked.streamedBytes && report.loadedBytes < cooked.pak.size());

    // Damage anywhere never gets past validation into a crash.
    fuzz(cooked.pak, 5000);

    // GS memory holds one scene's textures: two that would not fit together do.
    const auto big = [&](const char* name, std::uint8_t shade) {
        p2e::Canvas canvas(512, 512);
        canvas.rect(0, 0, 512, 512, {shade, shade, shade, 255});
        p2e::writeFileAtomic(dir / name, canvas.tga());
        return project.importAsset(dir / name);
    };
    const p2e::Id textures[2] = {big("one.tga", 80), big("two.tga", 160)};
    const auto use = [](p2e::Scene& s, p2e::Id texture) {
        for (auto& e : s.entities)
            if (e.name == "Own") e.mesh->texture = texture;
    };
    use(first, textures[0]);
    use(second, textures[1]);
    p2e::saveScene(project, second, "scenes/second.p2scene");
    const p2e::CookResult large = p2e::cook(project, first);
    CHECK(large.blockers.empty() && large.textureBytes > 1024 * 1024 && large.textureBytes <= P2E_GS_TEXTURE_BYTES);
    const p2e::BudgetReport two = p2e::analyzeBudget(project, large);
    CHECK(two.fits() && two.textureBytes + two.clutBytes == large.textureBytes);
}

} // namespace scale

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
    const std::size_t residentSize = reinterpret_cast<const P2ePakHeader*>(data.data())->resident_size;
    for (std::size_t n = 0; n < cooked.pak.size(); n += 7)
        if (n != residentSize) CHECK(p2e_pak_open(&pak, data.data(), n) != P2E_OK);

    fuzz(cooked.pak, 20000);

    fs::remove_all(dir);
    adpcm();
    platformer(dir);
    fs::remove_all(dir);
    firstPerson(dir);
    fs::remove_all(dir);
    gltf(dir);
    fs::remove_all(dir);
    play::run(dir);
    fs::remove_all(dir);
    sample::run(dir);
    fs::remove_all(dir);
    sample::prefabs(dir);
    fs::remove_all(dir);
    scale::run(dir);
    fs::remove_all(dir);
    scale::streaming(dir);
    fs::remove_all(dir);
    indexedTextures(dir / "indexed");
    budgets(dir / "bench");
    telemetry(dir);
    fs::remove_all(dir);
    std::printf(failures ? "%d check(s) failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
