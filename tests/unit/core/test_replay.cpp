// The same inputs twice must give the same state, step by step. State is compared
// exactly within this run only; committed positions have a tolerance, because CI
// builds with three compilers that round differently.
#include <array>
#include <cmath>
#include <cstring>
#include <set>
#include <vector>

#include "../support/state.hpp"
#include "areas.hpp"
#include "harness.hpp"

namespace {

struct Hold {
    int frames;
    P2eInput input;
};

struct Run {
    std::vector<std::uint64_t> trace;          // a hash after every step
    std::vector<std::uint8_t> last;            // the whole state after the last one
    std::vector<std::array<float, 3>> marks;   // the player after each hand-written hold
    std::uint32_t sounds = 0, scenes = 1;
};

// Plays the holds, then `wander` steps of pseudo-random pad input, following
// scene changes. `fill` dirties the arena first: nothing may rely on zeros.
Run play(const std::vector<std::uint8_t>& bytes, const std::vector<Hold>& holds, int wander, std::uint8_t fill)
{
    Run out;
    const auto data = aligned(bytes);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), bytes.size()) == P2E_OK);
    std::vector<Block> arena(p2e_pak_world_memory(&pak) / 16 + 1);
    P2eWorld w;
    P2eGame game{};
    const auto start = [&](std::uint32_t scene) {
        std::memset(arena.data(), fill, arena.size() * 16);
        std::memset(&w, fill, sizeof w);
        CHECK(p2e_world_init(&w, &pak, scene, arena.data(), arena.size() * 16) == P2E_OK);
        p2e_world_bind(&w, nullptr, 0, &game);
    };
    start(pak.header->startup_scene);
    const auto step = [&](const P2eInput& input) {
        p2e_world_update(&w, 1.0f / 60.0f, &input);
        out.trace.push_back(stateHash(w));
        out.sounds += w.sound_count;
        w.sound_count = 0;
        if (w.next_scene != P2E_NONE) {
            out.scenes++;
            start(w.next_scene);
        }
    };
    for (const Hold& h : holds) {
        for (int i = 0; i < h.frames; i++) step(h.input);
        const float* at = p2e_position(&w, p2e_player(&w));
        out.marks.push_back({at[0], at[1], at[2]});
    }
    std::mt19937 rng(2024); // the engine's sequence is fixed by the standard; distributions are not
    P2eInput input{};
    const std::uint32_t buttons[] = {0, P2E_PAD_LEFT, P2E_PAD_RIGHT, P2E_PAD_UP, P2E_PAD_DOWN,
                                     P2E_PAD_CROSS, P2E_PAD_SQUARE, P2E_PAD_RIGHT | P2E_PAD_CROSS};
    const auto axis = [&] { return static_cast<float>(static_cast<int>(rng() % 5) - 2) * 0.5f; };
    for (int i = 0; i < wander; i++) {
        if (i % 20 == 0) {
            input.buttons = buttons[rng() % (sizeof buttons / sizeof buttons[0])];
            input.left_x = axis();
            input.left_y = axis();
            input.right_x = axis();
            input.right_y = axis();
        }
        step(input);
    }
    State s;
    capture(s, w);
    out.last = s.bytes;
    return out;
}

void replay(const p2e::Project& project, const std::vector<Hold>& holds, const std::vector<std::array<float, 3>>& expected,
            float tolerance)
{
    const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project));
    const Run a = play(cooked.pak, holds, 3000, 0x00), b = play(cooked.pak, holds, 3000, 0xA5);
    CHECK(a.trace.size() == b.trace.size());
    std::size_t differs = 0;
    while (differs < a.trace.size() && differs < b.trace.size() && a.trace[differs] == b.trace[differs]) differs++;
    if (differs != a.trace.size()) std::printf("  the two runs first differ at step %zu\n", differs);
    CHECK(differs == a.trace.size());
    CHECK(a.last == b.last);
    CHECK(a.sounds == b.sounds && a.scenes == b.scenes);
    CHECK(a.sounds > 0);
    // The run did something: a trace of one repeated state would compare equal too.
    CHECK(std::set<std::uint64_t>(a.trace.begin(), a.trace.end()).size() > a.trace.size() / 2);

    CHECK(a.marks.size() == expected.size());
    for (std::size_t i = 0; i < a.marks.size() && i < expected.size(); i++) {
        bool near = true;
        for (int k = 0; k < 3; k++) near &= std::fabs(a.marks[i][k] - expected[i][k]) <= tolerance;
        if (!near) std::printf("  hold %zu ended at %.3f %.3f %.3f\n", i, a.marks[i][0], a.marks[i][1], a.marks[i][2]);
        CHECK(near);
    }
}

} // namespace

void replayTests(const fs::path& dir)
{
    const P2eInput none{}, left{P2E_PAD_LEFT, 0, 0, 0, 0}, right{P2E_PAD_RIGHT, 0, 0, 0, 0},
        jumpRight{P2E_PAD_RIGHT | P2E_PAD_CROSS, 0, 0, 0, 0};
    replay(p2e::createPlatformerProject(dir / "2d", "Platformer"),
           {{60, none}, {30, right}, {20, jumpRight}, {60, none}, {30, left}},
           {{80, 369, 0}, {180, 369, 0}, {246.667f, 271.5f, 0}, {246.667f, 369, 0}, {146.667f, 369, 0}},
           0.5f); // canvas pixels

    const P2eInput ahead{0, 0, -1, 0, 0}, turn{0, 0, 0, 1, 0}, strafe{0, 1, 0, 0, 0}, jump{P2E_PAD_CROSS, 0, -1, 0, 0};
    replay(p2e::createFirstPersonProject(dir / "3d", "Station"),
           {{30, none}, {45, ahead}, {20, turn}, {40, ahead}, {30, strafe}, {60, jump}},
           {{0, 1.5f, 4}, {0, 1.5f, 1}, {0, 1.5f, 1}, {1.913f, 1.5f, -0.858f}, {3.306f, 1.5f, 0.577f}, {5.7f, 1.5f, -2.21f}},
           0.05f); // world units
}
