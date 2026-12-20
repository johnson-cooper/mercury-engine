// End-to-end integration test for samples/skills_hud (14-skill RPG Global HUD).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "../support/check.hpp"
#include "cook.hpp"
#include "p2e/game.h"
#include "p2e/runtime.h"
#include "p2e/save.h"

namespace fs = std::filesystem;

struct MemoryStore {
    std::map<std::string, std::vector<std::uint8_t>> files;
    static int read(void* ctx, const char* name, void* data, int cap)
    {
        auto& s = *static_cast<MemoryStore*>(ctx);
        const auto it = s.files.find(name);
        if (it == s.files.end()) return 0;
        const int n = static_cast<int>(std::min<std::size_t>(it->second.size(), static_cast<std::size_t>(cap)));
        std::memcpy(data, it->second.data(), static_cast<std::size_t>(n));
        return n;
    }
    static int write(void* ctx, const char* name, const void* data, int size)
    {
        auto& s = *static_cast<MemoryStore*>(ctx);
        const auto* p = static_cast<const std::uint8_t*>(data);
        s.files[name].assign(p, p + size);
        return 0;
    }
    P2eStorage storage() { return {this, read, write}; }
};

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: p2e_skills_hud_tests <project.p2proj>\n");
        return 2;
    }
    const p2e::Project project = p2e::loadProject(fs::path(argv[1]));
    const p2e::Scene startScene = p2e::loadScene(project, project.startupScene);
    const p2e::CookResult cooked = p2e::cook(project, startScene, nullptr, project.startupScene);
    CHECK(cooked.blockers.empty() && cooked.warnings.empty());
    CHECK(cooked.scenes.size() == 2); // dungeon + crypt, both merged with Global HUD

    std::vector<Block> pakMem((cooked.pak.size() + sizeof(Block) - 1) / sizeof(Block));
    std::memcpy(pakMem.data(), cooked.pak.data(), cooked.pak.size());
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, pakMem.data(), cooked.pak.size()) == P2E_OK);

    std::vector<Block> arena((p2e_pak_world_memory(&pak) + sizeof(Block) - 1) / sizeof(Block));
    P2eWorld w{};
    P2eGame game{};
    const auto loadScene = [&](std::uint32_t entry) {
        CHECK(p2e_world_init(&w, &pak, entry, arena.data(), arena.size() * sizeof(Block)) == P2E_OK);
        CHECK(p2e_world_bind(&w, p2e_behaviours, p2e_behaviour_count, &game) == 0);
    };
    const auto step = [&](std::uint32_t buttons = 0, float ly = 0.0f) {
        P2eInput in{};
        in.buttons = buttons;
        in.left_y = ly;
        p2e_world_update(&w, 1.0f / 60.0f, &in);
    };

    loadScene(pak.header->startup_scene);
    step();

    // Verify ONLY v0..v13 are used; v14..v255 are ALL zero!
    for (std::uint32_t i = 14; i < P2E_VARS; i++) CHECK(game.var[i] == 0);
    CHECK(!p2e_ui_panel_visible(&w, "skills_menu"));
    CHECK(p2e_player_control(&w) == 1);

    // 1. Explore 3D dungeon briefly.
    const std::uint32_t player = p2e_player(&w);
    const float startZ = w.entities[player].position[2];
    for (int i = 0; i < 15; i++) step(0, -1.0f);
    const float movedZ = w.entities[player].position[2];
    CHECK(movedZ < startZ - 0.5f);

    // 2. Press Select to open Skills Menu -> panel visible, FPS control paused, dungeon stays loaded.
    step(P2E_PAD_SELECT);
    step(0);
    CHECK(p2e_ui_panel_visible(&w, "skills_menu"));
    CHECK(p2e_player_control(&w) == 0);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "detail.name"), "ATTACK") == 0);

    // 3. Navigate D-pad Down twice to Mining (index 2): FPS player does NOT move!
    step(P2E_PAD_DOWN);
    step(0);
    step(P2E_PAD_DOWN);
    step(0);
    CHECK(std::fabs(w.entities[player].position[2] - movedZ) < 1e-5f);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "detail.name"), "MINING") == 0);
    const std::int32_t miningXpBefore = game.var[2];
    CHECK(miningXpBefore == 240);
    CHECK(p2e_ui_get_progress(&w, "detail.pct") > 0.0f && p2e_ui_get_progress(&w, "detail.pct") < 1.0f);

    // 4. Press Cross to train Mining (+125 XP) -> XP, progress bar, and details update live without extra persistent vars.
    step(P2E_PAD_CROSS);
    step(0);
    CHECK(game.var[2] == miningXpBefore + 125);
    for (std::uint32_t i = 14; i < P2E_VARS; i++) CHECK(game.var[i] == 0);

    // 5. Navigate right column to Magic (col 1, row 5 = index 12): Right -> Down x3.
    step(P2E_PAD_RIGHT); // col 1, row 2 = Prayer (index 9)
    step(0);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "detail.name"), "PRAYER") == 0);
    step(P2E_PAD_DOWN); step(0); // Crafting (10)
    step(P2E_PAD_DOWN); step(0); // Pyromancy (11)
    step(P2E_PAD_DOWN); step(0); // Magic (12)
    CHECK(std::strcmp(p2e_ui_get_text(&w, "detail.name"), "MAGIC") == 0);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "detail.xp"), "520") == 0);

    // 6. Press Circle to close menu -> normal gameplay resumes immediately without reloading scene!
    step(P2E_PAD_CIRCLE);
    step(0);
    CHECK(!p2e_ui_panel_visible(&w, "skills_menu"));
    CHECK(p2e_player_control(&w) == 1);
    for (int i = 0; i < 10; i++) step(0, -1.0f);
    CHECK(w.entities[player].position[2] < movedZ - 0.3f);

    // 7. Reopen menu -> focus automatically restored to Magic!
    step(P2E_PAD_SELECT);
    step(0);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "detail.name"), "MAGIC") == 0);
    step(P2E_PAD_CIRCLE);
    step(0);

    // 8. Save slot 0, switch to Crypt scene (Global HUD re-syncs from v0..v13), verify persistence.
    MemoryStore store;
    const P2eStorage storage = store.storage();
    CHECK(p2e_save_slot(&storage, &w, 0) == P2E_SAVE_OK);
    CHECK(store.files["slot0a.sav"].size() == 292); // 1 MC cluster!
    loadScene(cooked.scenes[1].entry); // Crypt
    step();
    CHECK(!p2e_ui_panel_visible(&w, "skills_menu"));
    CHECK(std::strcmp(p2e_ui_get_text(&w, "m.xp"), "365") == 0); // trained Mining XP survived transition!
    for (std::uint32_t i = 14; i < P2E_VARS; i++) CHECK(game.var[i] == 0);

    // 9. Reload save into fresh P2eGame -> all 14 skill XP values restored.
    P2eGame reloaded{};
    std::uint32_t savedScene = P2E_NONE;
    CHECK(p2e_load_slot(&storage, &pak, 0, &reloaded, &savedScene) == P2E_SAVE_OK);
    CHECK(savedScene == pak.header->startup_scene && reloaded.var[2] == 365 && reloaded.var[12] == 520);

    return checkResult();
}
