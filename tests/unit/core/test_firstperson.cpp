#include "areas.hpp"
#include "harness.hpp"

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

void firstPersonTests(const fs::path& dir)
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
