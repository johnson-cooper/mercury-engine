// The golden PAK played by p2e_runtime alone: no cooker, no editor, no window.
// Links the golden project's own behaviours, as a platform would.
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>

#include "support/check.hpp"
#include "support/state.hpp"
#include "p2e/save.h"

namespace {

std::vector<std::uint8_t> read(const char* path)
{
    std::vector<std::uint8_t> out;
    if (std::FILE* f = std::fopen(path, "rb")) {
        std::uint8_t buffer[4096];
        for (std::size_t n; (n = std::fread(buffer, 1, sizeof buffer, f)) > 0;) out.insert(out.end(), buffer, buffer + n);
        std::fclose(f);
    }
    return out;
}

// What a platform does, minus drawing to a screen and making noise.
struct Machine {
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld w{};
    P2eGame game{};
    std::vector<std::uint64_t> trace; // one state hash per step
    std::uint32_t sounds = 0, scenes = 0;
    std::uint8_t fill;

    explicit Machine(const std::vector<std::uint8_t>& bytes, std::uint8_t arenaFill = 0) : fill(arenaFill)
    {
        data = aligned(bytes);
        CHECK(p2e_pak_open(&pak, data.data(), bytes.size()) == P2E_OK);
        if (!pak.header) return;
        arena.resize(p2e_pak_world_memory(&pak) / 16 + 1);
        start(pak.header->startup_scene);
    }
    void start(std::uint32_t scene)
    {
        std::memset(arena.data(), fill, arena.size() * 16); // the runtime must not rely on zeros
        CHECK(p2e_world_init(&w, &pak, scene, arena.data(), arena.size() * 16) == P2E_OK);
        CHECK(p2e_world_bind(&w, p2e_behaviours, p2e_behaviour_count, &game) == 0);
        scenes++;
    }
    // Returns true when the step ended in a scene change.
    bool step(P2eInput input = {})
    {
        p2e_world_update(&w, 1.0f / 60.0f, &input);
        p2e_save_service(&w, nullptr);
        trace.push_back(stateHash(w));
        sounds += w.sound_count;
        w.sound_count = 0;
        if (w.next_scene == P2E_NONE) return false;
        start(w.next_scene);
        return true;
    }
    void steps(int n, P2eInput input = {})
    {
        for (int i = 0; i < n; i++) step(input);
    }
    // Holds `input` until `done`; false if it never is within `most` steps.
    template <class Done> bool until(P2eInput input, Done done, int most = 600)
    {
        for (int i = 0; i < most; i++) {
            if (step(input) || done()) return true;
        }
        return false;
    }
    const float* player() { return p2e_position(&w, p2e_player(&w)); }
};

struct Drawn {
    int cameras = 0, meshes = 0, quads = 0, sprites = 0;
};

Drawn draw(const P2eWorld& world)
{
    Drawn out;
    P2eRenderer r{};
    r.ctx = &out;
    r.set_view = [](void* c, const P2eView*) { static_cast<Drawn*>(c)->cameras++; };
    r.draw_mesh = [](void* c, const P2eMeshDraw*) { static_cast<Drawn*>(c)->meshes++; };
    r.draw_quads = [](void* c, std::uint32_t, const P2eQuad*, std::uint32_t n, const std::uint8_t*) {
        static_cast<Drawn*>(c)->quads += static_cast<int>(n);
    };
    r.draw_sprite = [](void* c, const P2eSpriteDraw*) { static_cast<Drawn*>(c)->sprites++; };
    p2e_world_draw(&world, &r);
    return out;
}

// The whole fixture, start to start. Positions are compared with a tolerance
// because compilers round differently: 0.5 canvas pixels in 2D, 0.05 units in 3D.
void play(Machine& m)
{
    const std::uint32_t yard = m.pak.header->startup_scene;

    // Yard (2D): fall onto the ground, whose top is y = 384.
    m.steps(60);
    CHECK(m.w.player.grounded && std::fabs(m.player()[0] - 96) < 0.5f && std::fabs(m.player()[1] - 369) < 0.5f);
    CHECK(m.w.collectibles == 1 && m.w.collected == 0 && m.w.scene->music != P2E_NONE);
    CHECK(m.game.var[0] == 60 && m.game.var[1] >= 1 && m.game.var[1] <= 2); // script updates and timer
    const Drawn yardDrawn = draw(m.w);
    CHECK(yardDrawn.cameras == 0 && yardDrawn.meshes == 0 && yardDrawn.quads > 60);

    // A jump peaks and lands where it started.
    float top = 369;
    for (int i = 0; i < 60; i++) {
        m.step({i < 30 ? P2E_PAD_CROSS : 0u, 0, 0, 0, 0});
        if (m.player()[1] < top) top = m.player()[1];
    }
    CHECK(top < 369 - 80 && top > 369 - 110 && m.w.player.grounded && std::fabs(m.player()[1] - 369) < 0.5f);

    const P2eInput right{P2E_PAD_RIGHT, 0, 0, 0, 0};
    m.steps(60, right); // one second at 200 px/s
    CHECK(std::fabs(m.player()[0] - 296) < 0.5f && m.w.collected == 1);
    const std::uint32_t before = m.scenes;
    CHECK(m.until(right, [&] { return m.scenes != before; })); // the exit, after its fade
    CHECK(m.game.var[2] == 1 && m.game.var[3] == 1);             // through the script zone
    CHECK(m.w.scene_entry != yard);

    // Hall (3D): the walker stands, then walks to the shut door (near face z = -4.8).
    const P2eInput ahead{0, 0, -1, 0, 0}, back{0, 0, 1, 0, 0}, left{0, -1, 0, 0, 0}, sideways{0, 1, 0, 0, 0};
    m.steps(30);
    CHECK(m.w.player.grounded && std::fabs(m.player()[1] - 1.5f) < 0.05f && std::fabs(m.player()[2] - 6) < 0.05f);
    CHECK(m.w.collectibles == 1 && m.w.collected == 0 && m.w.scene->collision != P2E_NONE);
    const Drawn hallDrawn = draw(m.w);
    CHECK(hallDrawn.cameras == 1 && hallDrawn.meshes > 8);
    m.steps(200, ahead);
    CHECK(m.w.collected == 1 && std::fabs(m.player()[0]) < 0.05f && std::fabs(m.player()[2] + 4.5f) < 0.05f);

    // A pool of two shots: the third is refused, and they return after half a second.
    for (int i = 0; i < 3; i++) {
        m.step({P2E_PAD_TRIANGLE, 0, 0, 0, 0});
        m.step();
    }
    CHECK(m.game.var[4] == 2 && m.game.var[6] == 1);
    m.steps(60);
    CHECK(m.game.var[5] == 2);

    CHECK(m.until(back, [&] { return m.player()[2] >= 0; }));
    CHECK(m.until(left, [&] { return m.player()[0] <= -3; }));
    m.step({P2E_PAD_SQUARE, 0, 0, 0, 0}); // the console opens the door
    m.steps(90);
    CHECK(m.until(sideways, [&] { return m.player()[0] >= 0; }));
    const std::uint32_t hall = m.w.scene_entry, visits = m.scenes;
    CHECK(m.until(ahead, [&] { return m.scenes != visits; })); // through, to the way out
    CHECK(m.w.scene_entry == yard && hall != yard);
    CHECK(m.sounds == 5); // jump, coin, exit, cell, console
}

} // namespace

int main()
{
    for (const char* path : {P2E_FIXTURE_DIR "/golden/GAME.PAK", P2E_FIXTURE_DIR "/golden/GAME6.PAK",
                             P2E_FIXTURE_DIR "/golden/GAME7.PAK",
                             P2E_FIXTURE_DIR "/golden/GAME8.PAK", P2E_FIXTURE_DIR "/golden/GAME9.PAK",
                             P2E_FIXTURE_DIR "/golden/GAME10.PAK", P2E_FIXTURE_DIR "/golden/GAME11.PAK",
                             P2E_FIXTURE_DIR "/golden/GAME12.PAK", P2E_FIXTURE_DIR "/golden/GAME13.PAK"}) {
        const auto old = read(path);
        CHECK(old.size() >= 64);
        if (old.size() < 64) return checkResult();
        const auto data = aligned(old);
        P2ePak pak{};
        CHECK(p2e_pak_open(&pak, data.data(), old.size()) == P2E_ERR_VERSION);
        CHECK(p2e_pak_open(&pak, data.data(), 64) == P2E_ERR_VERSION);
        CHECK(p2e_pak_open(&pak, data.data(), 8) == P2E_ERR_VERSION);
        CHECK(p2e_pak_open(&pak, data.data(), 7) == P2E_ERR_FORMAT);
    }
    const std::vector<std::uint8_t> bytes = read(P2E_FIXTURE_DIR "/golden/GAME14.PAK");
    CHECK(!bytes.empty() && bytes.size() < 200 * 1024);
    if (bytes.empty()) return checkResult();

    {
        // A format bump stops here. tests/fixtures/README.md says what to do.
        P2ePak pak{};
        const auto data = aligned(bytes);
        CHECK(p2e_pak_open(&pak, data.data(), 79) == P2E_ERR_FORMAT);
        const P2eResult opened = p2e_pak_open(&pak, data.data(), bytes.size());
        CHECK(opened == P2E_OK);
        if (opened != P2E_OK) return checkResult();
        CHECK(pak.header->version == 14 && pak.header->content_hash == 0x165776b9945e3ce4ull);
        const auto yard = pak.header->startup_scene;
        CHECK(pak.entries[yard].asset_id == 0x8a9c32d2db8dd43dull);
        CHECK(p2e_pak_entity_index(&pak, yard, 0xe100000000000001ull) == 11);
        CHECK(p2e_pak_entity_id(&pak, yard, 11) == 0xe100000000000001ull);
    }

    Machine first(bytes);
    play(first);

    // The same inputs again, from a fresh load over a dirty arena: the same state at every step.
    Machine again(bytes, 0xA5);
    play(again);
    CHECK(first.trace.size() == again.trace.size());
    CHECK(first.trace == again.trace);
    CHECK(first.sounds == again.sounds);
    return checkResult();
}
