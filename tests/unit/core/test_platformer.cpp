#include "areas.hpp"
#include "harness.hpp"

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

void platformerTests(const fs::path& dir)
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
