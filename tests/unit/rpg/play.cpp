// Creates the rpg template, cooks it and finishes it from the pad under both rule
// sets (replay.h), with saves kept in memory. Then the refusals: nothing to
// continue, a full bag at a chest.
#include "cook.hpp"
#include "replay.h"

#include <cstring>
#include <exception>
#include <map>
#include <string>
#include <vector>

namespace {

struct alignas(P2E_ALIGN) Block { unsigned char bytes[P2E_ALIGN]; };

// The platform, reduced to what the game asks of one.
struct Console {
    std::map<std::string, std::string> card;
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eGame game{};
    P2eWorld world{};
    P2eStorage storage{};
    std::uint32_t most_events = 0, dropped = 0;

    Console()
    {
        storage.ctx = this;
        storage.read = [](void* ctx, const char* name, void* out, int capacity) -> int {
            const auto& card = static_cast<Console*>(ctx)->card;
            const auto it = card.find(name);
            if (it == card.end()) return 0;
            const int n = static_cast<int>(it->second.size()) < capacity ? static_cast<int>(it->second.size()) : capacity;
            std::memcpy(out, it->second.data(), static_cast<std::size_t>(n));
            return n;
        };
        storage.write = [](void* ctx, const char* name, const void* in, int size) -> int {
            static_cast<Console*>(ctx)->card[name].assign(static_cast<const char*>(in), static_cast<std::size_t>(size));
            return 0;
        };
    }
    bool enter(std::uint32_t scene)
    {
        return p2e_world_init(&world, &pak, scene, arena.data(), arena.size() * sizeof(Block)) == P2E_OK &&
               p2e_world_bind(&world, p2e_behaviours, p2e_behaviour_count, &game) == 0;
    }
    bool boot(const std::vector<std::uint8_t>& cooked)
    {
        data.assign((cooked.size() + P2E_ALIGN - 1) / P2E_ALIGN, {});
        std::memcpy(data.data(), cooked.data(), cooked.size());
        game = {};
        if (p2e_pak_open(&pak, data.data(), cooked.size()) != P2E_OK) return false;
        arena.assign((p2e_pak_world_memory(&pak) + P2E_ALIGN - 1) / P2E_ALIGN, {});
        return enter(pak.header->startup_scene);
    }
    bool step(const P2eInput& input)
    {
        p2e_world_update(&world, 1.0f / 60.0f, &input);
        p2e_save_service(&world, &storage);
        world.sound_count = 0;
        dropped += world.dropped_events;
        world.dropped_events = 0;
        return world.next_scene == P2E_NONE || enter(world.next_scene);
    }
    bool run(int steps, std::uint32_t buttons = 0)
    {
        for (int i = 0; i < steps; i++)
            if (!step({i == 0 ? buttons : 0u, 0, 0, 0, 0})) return false;
        return true;
    }
    bool shown(const char* tag) const
    {
        const auto e = p2e_find(&world, p2e_hash(tag), P2E_NONE);
        return e != P2E_NONE && p2e_enabled(&world, e);
    }
};

int fail(const char* what)
{
    std::printf("FAIL %s\n", what);
    return 1;
}

} // namespace

int main(int argc, char** argv)
try {
    if (argc != 3) return fail("usage: p2e_rpg_tests <folder> <expected.txt>");
    namespace fs = std::filesystem;
    fs::create_directories(argv[1]);
    const auto project = p2e::createRpgProject(fs::path(argv[1]) / p2e::idToString(p2e::newId()), "The Quiet Bell");
    const auto cooked = p2e::cook(project, p2e::loadScene(project));
    for (const auto& issue : cooked.blockers) std::puts(issue.c_str());
    for (const auto& issue : cooked.warnings) std::puts(issue.c_str());
    if (!cooked.blockers.empty() || !cooked.warnings.empty()) return fail("the template cooks with complaints");

    Console console;
    if (!console.boot(cooked.pak)) return fail("boot");
    RpgReplay replay;
    rpg_replay_init(&replay);
    while (!replay.finished && !replay.failed) {
        const P2eInput input = rpg_input(&replay, &console.world);
        if (!console.step(input)) return fail("scene change");
    }
    if (replay.failed) {
        char now[256];
        const float* at = p2e_position(&console.world, p2e_player(&console.world));
        rpg_report(&replay, &console.world, now, sizeof now);
        std::printf("instruction %d, rules %u, place %d, mode %d, at %.0f,%.0f: %s\n", replay.failed - 1, replay.rules,
                    p2e_var(&console.world, RV_PLACE), p2e_var(&console.world, RV_MODE), at ? at[0] : 0.0f, at ? at[1] : 0.0f,
                    now);
        return fail("the replay stuck");
    }
    std::string got;
    for (const auto& line : replay.result) {
        std::printf("P2E rpg result %s\n", line);
        got += line;
        got += '\n';
    }
    if (console.dropped) return fail("events were dropped");
    std::string expected;
    for (const char c : p2e::readFile(argv[2]))
        if (c != '\r') expected += c;
    if (got != expected) return fail("the result lines differ from expected.txt");

    // Nothing saved: Continue says so and stays.
    console.card.clear();
    if (!console.boot(cooked.pak) || !console.run(20) || !console.run(2, P2E_PAD_DOWN) || !console.run(3, P2E_PAD_CROSS))
        return fail("boot for Continue");
    if (p2e_var(&console.world, RV_PLACE) != RP_TITLE || !console.shown("say-nosave"))
        return fail("an empty card should say there is no save");

    // New Game, then the village chest with a bag already full of tonics.
    if (!console.boot(cooked.pak) || !console.run(20) || !console.run(20, P2E_PAD_CROSS) || !console.run(60, P2E_PAD_CROSS))
        return fail("boot for the chest");
    if (p2e_var(&console.world, RV_PLACE) != RP_TOWN) return fail("New Game");
    std::uint32_t name = 0;
    if (!p2e_item_held(&console.world, 0, &name) || name != p2e_hash("reed_knife") ||
        !p2e_item_held(&console.world, 1, &name) || name != p2e_hash("tonic") || p2e_item_held(&console.world, 2, &name))
        return fail("held items in authored order");
    if (p2e_item_give(&console.world, p2e_hash("tonic"), 100) != 8) return fail("the bag holds nine tonics");
    float* at = p2e_position(&console.world, p2e_player(&console.world));
    at[0] = 144;
    at[1] = 308;
    if (!console.run(2) || !console.run(3, P2E_PAD_CROSS)) return fail("at the chest");
    if (p2e_var(&console.world, RV_CHESTS) != 0 || !console.shown("say-full")) return fail("a full bag leaves the chest shut");
    p2e_item_take(&console.world, p2e_hash("tonic"), 2);
    if (!console.run(3, P2E_PAD_CROSS)) return fail("at the chest again");
    if (p2e_var(&console.world, RV_CHESTS) != 1 || p2e_item_count(&console.world, p2e_hash("tonic")) != 9)
        return fail("the chest opens once there is room");
    std::puts("RPG tests passed");
    return 0;
} catch (const std::exception& e) {
    std::puts(e.what());
    return 1;
}
