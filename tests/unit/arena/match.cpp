#include "cook.hpp"
#include "replay.h"

#include <cstring>
#include <exception>
#include <vector>

int main(int argc, char** argv)
try {
    if (argc != 3) return 1;
    namespace fs = std::filesystem;
    fs::create_directories(argv[1]);
    const auto project = p2e::createArenaProject(fs::path(argv[1]) / p2e::idToString(p2e::newId()), "Foundry Circuit");
    const auto cooked = p2e::cook(project, p2e::loadScene(project));
    for (const auto& issue : cooked.blockers) std::puts(issue.c_str());
    for (const auto& issue : cooked.warnings) std::puts(issue.c_str());
    if (!cooked.blockers.empty() || !cooked.warnings.empty()) return 1;
    struct alignas(P2E_ALIGN) Block { unsigned char bytes[P2E_ALIGN]; };
    std::vector<Block> data((cooked.pak.size() + P2E_ALIGN - 1) / P2E_ALIGN);
    std::memcpy(data.data(), cooked.pak.data(), cooked.pak.size());
    P2ePak pak{};
    if (p2e_pak_open(&pak, data.data(), cooked.pak.size()) != P2E_OK) return 1;
    const auto bytes = p2e_pak_world_memory(&pak);
    std::vector<Block> arena((bytes + P2E_ALIGN - 1) / P2E_ALIGN);
    P2eGame game{};
    P2eWorld world{};
    if (p2e_world_init(&world, &pak, pak.header->startup_scene, arena.data(), bytes) != P2E_OK ||
        p2e_world_bind(&world, p2e_behaviours, p2e_behaviour_count, &game)) return 1;
    ArenaReplay replay{};
    unsigned step = 0;
    while (step++ < ARENA_STEPS && !p2e_var(&world, 7)) {
        const auto input = arena_input(&world);
        arena_record(&replay, &input);
        p2e_world_update(&world, 1.0f / 60.0f, &input);
        arena_watch(&world, &replay);

    }
    char result[256];
    arena_report(&world, &replay, result, sizeof result);
    std::printf("P2E arena result %s\nP2E arena steps=%u stress=%d max_projectiles=%d\n",
                result, step - 1, replay.stress_frames, replay.max_projectiles);
    auto expected = p2e::readFile(argv[2]);
    while (!expected.empty() && (expected.back() == '\n' || expected.back() == '\r')) expected.pop_back();
    if (!arena_pass(&world, &replay) || expected != result) return 1;

    const P2eInput restart{P2E_PAD_START, 0, 0, 0, 0};
    p2e_world_update(&world, 1.0f / 60.0f, &restart);
    const auto banner = p2e_find(&world, p2e_hash("arena-win"), P2E_NONE);
    if (world.next_scene != pak.header->startup_scene || !p2e_enabled(&world, banner)) return 1;
    if (p2e_world_init(&world, &pak, world.next_scene, arena.data(), bytes) != P2E_OK ||
        p2e_world_bind(&world, p2e_behaviours, p2e_behaviour_count, &game)) return 1;
    const P2eInput neutral{};
    p2e_world_update(&world, 1.0f / 60.0f, &neutral);
    return !p2e_var(&world, 0) && !p2e_var(&world, 7) && p2e_health(&world, p2e_player(&world)) == 100 &&
        !p2e_enabled(&world, banner) ? 0 : 1;
} catch (const std::exception& e) {
    std::puts(e.what());
    return 1;
}
