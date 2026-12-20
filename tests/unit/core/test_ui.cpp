// Runtime UI bindings, non-destructive panel visibility, menu focus memory,
// player input suppression, progress bar sprites, and 256-variable Save Schema 4.
#include "areas.hpp"
#include "harness.hpp"

#include <chrono>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace {

struct alignas(P2E_ALIGN) Block {
    std::uint8_t bytes[P2E_ALIGN];
};

std::vector<Block> alignedPak(const std::vector<std::uint8_t>& bytes)
{
    std::vector<Block> out((bytes.size() + sizeof(Block) - 1) / sizeof(Block));
    std::memcpy(out.data(), bytes.data(), bytes.size());
    return out;
}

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

std::uint32_t crc32(const std::vector<std::uint8_t>& data)
{
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < data.size(); i++) {
        if (i < 28 || i >= 32) crc ^= data[i];
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void seal(std::vector<std::uint8_t>& data)
{
    const std::uint32_t c = crc32(data);
    for (int i = 0; i < 4; i++) data[28 + i] = static_cast<std::uint8_t>(c >> (8 * i));
}

struct DrawCounter {
    int quads = 0;
    int sprites = 0;
    int meshes = 0;
    std::uint8_t lastColor[4]{};
};

void drawCounted(const P2eWorld& world, DrawCounter& out)
{
    const auto setView = [](void*, const P2eView*) {};
    const auto drawMesh = [](void* ctx, const P2eMeshDraw*) { static_cast<DrawCounter*>(ctx)->meshes++; };
    const auto drawQuads = [](void* ctx, std::uint32_t, const P2eQuad*, std::uint32_t count, const std::uint8_t color[4]) {
        auto& c = *static_cast<DrawCounter*>(ctx);
        c.quads += static_cast<int>(count);
        std::memcpy(c.lastColor, color, 4);
    };
    const auto drawSprite = [](void* ctx, const P2eSpriteDraw* s) {
        auto& c = *static_cast<DrawCounter*>(ctx);
        c.sprites++;
        std::memcpy(c.lastColor, s->color, 4);
    };
    const P2eRenderer r{&out, setView, drawMesh, drawQuads, drawSprite, nullptr, nullptr};
    p2e_world_draw(&world, &r);
}

int gPanelStarts = 0;
int gPanelDestroys = 0;
int gPanelCounter = 0;

void panelStart(P2eWorld*, P2eScript* self)
{
    gPanelStarts++;
    self->state.i[0] = 77;
}

void panelUpdate(P2eWorld*, P2eScript* self, float)
{
    self->state.i[0]++;
    gPanelCounter = self->state.i[0];
}

void panelDestroy(P2eWorld*, P2eScript*) { gPanelDestroys++; }

void testBindingsPanelsAndBars(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir / "ui-proj", "UI Bindings");
    p2e::Scene scene;

    // Panel A (starts hidden) with a scripted child, a dynamic text child, an individually hidden subchild, and a bar.
    p2e::Entity panelA;
    panelA.id = p2e::newId();
    panelA.name = "PanelA";
    panelA.tag = "panel_a";
    panelA.enabled = false;
    panelA.transform2d = p2e::Transform2D{{0, 0}, 0, {1, 1}};
    scene.entities.push_back(panelA);

    p2e::Entity panelScript;
    panelScript.id = p2e::newId();
    panelScript.parent = panelA.id;
    panelScript.name = "PanelScript";
    panelScript.tag = "panel_script";
    panelScript.transform2d = p2e::Transform2D{{10, 10}, 0, {1, 1}};
    panelScript.script = p2e::Script{"panel_state"};
    scene.entities.push_back(panelScript);

    p2e::Entity dynText;
    dynText.id = p2e::newId();
    dynText.parent = panelA.id;
    dynText.name = "DynText";
    dynText.tag = "dyn_text";
    dynText.transform2d = p2e::Transform2D{{20, 20}, 0, {1, 1}};
    dynText.text = p2e::Text{"{ui:a}:{ui:b}:{ui:miss}", 12};
    scene.entities.push_back(dynText);

    p2e::Entity subHidden;
    subHidden.id = p2e::newId();
    subHidden.parent = panelA.id;
    subHidden.name = "SubHidden";
    subHidden.tag = "sub_hidden";
    subHidden.enabled = false;
    subHidden.transform2d = p2e::Transform2D{{40, 40}, 0, {1, 1}};
    subHidden.sprite = p2e::SpriteRenderer{0, {20, 20}, {255, 0, 0, 255}, 5, true};
    scene.entities.push_back(subHidden);

    p2e::Entity bar;
    bar.id = p2e::newId();
    bar.parent = panelA.id;
    bar.name = "Bar";
    bar.tag = "bar";
    bar.transform2d = p2e::Transform2D{{200, 100}, 0, {1, 1}};
    bar.sprite = p2e::SpriteRenderer{0, {100, 10}, {0, 255, 0, 255}, 6, true};
    scene.entities.push_back(bar);

    // Panel B (independent, starts visible)
    p2e::Entity panelB;
    panelB.id = p2e::newId();
    panelB.name = "PanelB";
    panelB.tag = "panel_b";
    panelB.transform2d = p2e::Transform2D{{300, 20}, 0, {1, 1}};
    panelB.sprite = p2e::SpriteRenderer{0, {30, 30}, {0, 128, 255, 255}, 4, true};
    scene.entities.push_back(panelB);

    // High-index variable text (> 63)
    p2e::Entity highVarText;
    highVarText.id = p2e::newId();
    highVarText.name = "HighVar";
    highVarText.tag = "high_var";
    highVarText.transform2d = p2e::Transform2D{{10, 200}, 0, {1, 1}};
    highVarText.text = p2e::Text{"{v127}/{v255}/{v999}", 12};
    scene.entities.push_back(highVarText);

    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty());
    const auto pakMem = alignedPak(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, pakMem.data(), cooked.pak.size()) == P2E_OK);
    std::vector<Block> arena((p2e_pak_world_memory(&pak) + sizeof(Block) - 1) / sizeof(Block));
    P2eWorld w{};
    P2eGame game{};
    CHECK(p2e_world_init(&w, &pak, pak.header->startup_scene, arena.data(), arena.size() * sizeof(Block)) == P2E_OK);
    static const P2eBehaviour behaviours[] = {{"panel_state", panelStart, panelUpdate, nullptr, nullptr, panelDestroy, 0}};
    gPanelStarts = gPanelDestroys = gPanelCounter = 0;
    CHECK(p2e_world_bind(&w, behaviours, 1, &game) == 0);

    // Panel A starts hidden; Panel B is visible.
    CHECK(!p2e_ui_panel_visible(&w, "panel_a"));
    CHECK(p2e_ui_panel_visible(&w, "panel_b"));
    const std::uint32_t eBar = p2e_find(&w, p2e_hash("bar"), P2E_NONE);
    const std::uint32_t eSub = p2e_find(&w, p2e_hash("sub_hidden"), P2E_NONE);
    CHECK(eBar != P2E_NONE && !p2e_visible(&w, eBar));

    // Step with Panel A hidden: script does NOT start, hidden panel emits 0 quads.
    const P2eInput empty{};
    p2e_world_update(&w, 1.0f / 60.0f, &empty);
    CHECK(gPanelStarts == 0 && gPanelDestroys == 0);
    DrawCounter dc0;
    drawCounted(w, dc0);
    const int baseQuads = dc0.quads; // PanelB (1) + HighVar ("0/0/0" = 5) = 6
    CHECK(baseQuads == 6);

    // Integer, float, text, progress, missing keys, clamping, UTF-8/length truncation.
    CHECK(p2e_ui_set_int(&w, "a", -42) == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "a"), "-42") == 0);
    std::int32_t gotInt = 0;
    CHECK(p2e_ui_get_int(&w, "a", &gotInt) == 1 && gotInt == -42);
    CHECK(p2e_ui_set_int(&w, "a", INT32_MIN) == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "a"), "-2147483648") == 0);
    CHECK(p2e_ui_set_int(&w, "a", INT32_MAX) == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "a"), "2147483647") == 0);
    CHECK(p2e_ui_set_int(&w, "a", 12) == 1);

    CHECK(p2e_ui_set_float(&w, "b", 3.14159f, 2) == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "b"), "3.14") == 0);
    CHECK(p2e_ui_set_float(&w, "b", -0.0001f, 2) == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "b"), "0.00") == 0);
    CHECK(p2e_ui_set_float(&w, "b", std::numeric_limits<float>::quiet_NaN(), 2) == 0);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "b"), "0.00") == 0); // unchanged on NaN

    // Long string truncation at P2E_UI_TEXT_BYTES - 1 (63 bytes) + NULL handling.
    const std::string longStr(100, 'X');
    CHECK(p2e_ui_set_text(&w, "long", longStr.c_str()) == 1);
    CHECK(std::strlen(p2e_ui_get_text(&w, "long")) == P2E_UI_TEXT_BYTES - 1);
    CHECK(p2e_ui_set_text(&w, "long", nullptr) == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "long"), "") == 0);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "miss"), "") == 0);
    CHECK(p2e_ui_get_int(&w, "miss", &gotInt) == 0);
    CHECK(p2e_ui_get_progress(&w, "miss") == 0.0f);

    // Progress clamping + left-anchored bar sprite geometry (left edge stays at 200 - 50 = 150).
    CHECK(p2e_ui_bind_bar(&w, eBar, "prog") == 1);
    CHECK(p2e_ui_set_progress(&w, "prog", 0.5f) == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "prog"), "50%") == 0);
    CHECK(std::fabs(p2e_ui_get_progress(&w, "prog") - 0.5f) < 1e-6f);
    CHECK(std::fabs(w.entities[eBar].scale[0] - 0.5f) < 1e-5f);
    CHECK(std::fabs(w.entities[eBar].position[0] - 175.0f) < 1e-4f); // left edge 175 - 25 = 150
    CHECK(p2e_ui_set_progress(&w, "prog", 2.5f) == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "prog"), "100%") == 0);
    CHECK(std::fabs(w.entities[eBar].position[0] - 200.0f) < 1e-4f);
    CHECK(p2e_ui_set_progress(&w, "prog", -3.0f) == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "prog"), "0%") == 0);
    CHECK(std::fabs(w.entities[eBar].scale[0]) < 1e-6f);
    CHECK(p2e_ui_set_progress(&w, "prog", std::numeric_limits<float>::quiet_NaN()) == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "prog"), "0%") == 0);

    // Show Panel A non-destructively: script runs start once, subHidden STAYS hidden, Panel B unaffected.
    CHECK(p2e_ui_set_panel_visible(&w, "panel_a", 1) == 1);
    CHECK(p2e_ui_panel_visible(&w, "panel_a") && p2e_ui_panel_visible(&w, "panel_b"));
    CHECK(p2e_visible(&w, eBar) && !p2e_visible(&w, eSub));
    p2e_world_update(&w, 1.0f / 60.0f, &empty);
    CHECK(gPanelStarts == 1 && gPanelDestroys == 0 && gPanelCounter == 78);

    // Draw with 0% progress bar (bar draws 0 quads) + DynText ("12:0.00:" = 8 chars).
    DrawCounter dc1;
    drawCounted(w, dc1);
    CHECK(dc1.quads == baseQuads + 8);
    // Set progress to 0.5 -> bar now emits 1 quad.
    CHECK(p2e_ui_set_progress(&w, "prog", 0.5f) == 1);
    p2e_world_transforms(&w);
    DrawCounter dc2;
    drawCounted(w, dc2);
    CHECK(dc2.quads == baseQuads + 8 + 1);

    // Hide Panel A, step, then show again: destroy NOT called, state preserved (78 -> 79, NOT reset to 77!).
    CHECK(p2e_ui_set_panel_visible(&w, "panel_a", 0) == 1);
    p2e_world_update(&w, 1.0f / 60.0f, &empty);
    CHECK(gPanelStarts == 1 && gPanelDestroys == 0 && gPanelCounter == 78);
    DrawCounter dc3;
    drawCounted(w, dc3);
    CHECK(dc3.quads == baseQuads); // Panel A completely skipped while hidden, Panel B still drawn
    CHECK(p2e_ui_set_panel_visible(&w, "panel_a", 1) == 1);
    p2e_world_update(&w, 1.0f / 60.0f, &empty);
    CHECK(gPanelStarts == 1 && gPanelDestroys == 0 && gPanelCounter == 79);
    CHECK(!p2e_visible(&w, eSub)); // child hidden state preserved across parent toggle!

    // High-index variables {v127} and {v255} expand in text; OOB {v999} reads 0.
    p2e_set_var(&w, 127, 42);
    p2e_set_var(&w, 255, -7);
    p2e_set_var(&w, 256, 999); // OOB no-op
    CHECK(p2e_var(&w, 127) == 42 && p2e_var(&w, 255) == -7 && p2e_var(&w, 256) == 0 && p2e_var(&w, 9999u) == 0);
    p2e_ui_set_panel_visible(&w, "panel_a", 0);
    p2e_world_transforms(&w);
    DrawCounter dcHigh;
    drawCounted(w, dcHigh);
    // PanelB (1) + "42/-7/0" (7) = 8
    CHECK(dcHigh.quads == 8);

    // Capacity bound test: filling all P2E_UI_BINDINGS (64) succeeds; 65th fails cleanly.
    p2e_ui_clear(&w);
    for (unsigned i = 0; i < P2E_UI_BINDINGS; i++) {
        const std::string key = "k" + std::to_string(i);
        CHECK(p2e_ui_set_int(&w, key.c_str(), static_cast<std::int32_t>(i)) == 1);
    }
    CHECK(p2e_ui_set_int(&w, "overflow_key", 1) == 0);
    // Updating an existing key still works when full.
    CHECK(p2e_ui_set_int(&w, "k0", 1234) == 1);
    CHECK(p2e_ui_get_int(&w, "k0", &gotInt) == 1 && gotInt == 1234);

    // Performance check: repeated unchanged writes take negligible time (no-op fast path).
    const auto t0 = std::chrono::steady_clock::now();
    const std::uint32_t id = p2e_hash("k0");
    for (int i = 0; i < 10000; i++) p2e_ui_set_int_id(&w, id, 1234);
    const auto t1 = std::chrono::steady_clock::now();
    const auto unchangedUs = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
    for (int i = 0; i < 10000; i++) p2e_ui_set_int_id(&w, id, i);
    const auto t2 = std::chrono::steady_clock::now();
    const auto changedUs = std::chrono::duration_cast<std::chrono::microseconds>(t2 - t1).count();
    std::printf("ui_bench: 10k unchanged=%lld us, 10k changed=%lld us, P2eGame=%zu B, world_arena=%zu B\n",
                static_cast<long long>(unchangedUs), static_cast<long long>(changedUs), sizeof(P2eGame),
                p2e_world_memory(&pak, pak.header->startup_scene));
    CHECK(unchangedUs < 500000);
}

void testFocusMultiColumnAndFpsLock(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir / "ui-fps", "UI FPS");
    p2e::Scene scene;

    // 3D room + FPS player + camera
    p2e::Entity player;
    player.id = p2e::newId();
    player.name = "Player";
    player.transform3d = p2e::Transform3D{{0, 1.7f, 2.0f}, {0, 0, 0}, {1, 1, 1}};
    player.camera = p2e::Camera{};
    player.fpsPlayer = p2e::FpsPlayer{};
    scene.entities.push_back(player);

    p2e::Entity floor;
    floor.id = p2e::newId();
    floor.name = "Floor";
    floor.transform3d = p2e::Transform3D{{0, -0.5f, 0}, {0, 0, 0}, {10, 1, 10}};
    floor.mesh = p2e::MeshRenderer{};
    floor.collider = p2e::Collider{true, {0, 0, 0}, {0.5f, 0.5f, 0.5f}};
    scene.entities.push_back(floor);

    // Two independent menu panels: 2-column grid (2x3) under menu1, plus 2 items under menu2.
    p2e::Entity m1;
    m1.id = p2e::newId();
    m1.name = "Menu1";
    m1.tag = "menu1";
    m1.transform2d = p2e::Transform2D{{0, 0}, 0, {1, 1}};
    scene.entities.push_back(m1);

    std::vector<p2e::Id> gridIds;
    for (int col = 0; col < 2; col++) {
        for (int row = 0; row < 3; row++) {
            p2e::Entity item;
            item.id = p2e::newId();
            item.parent = m1.id;
            item.name = "G" + std::to_string(col) + "_" + std::to_string(row);
            item.tag = "grid_item";
            item.transform2d = p2e::Transform2D{{50.0f + col * 160.0f, 100.0f + row * 40.0f}, 0, {1, 1}};
            item.sprite = p2e::SpriteRenderer{0, {40, 20}, {100, 100, 100, 255}, 10, true};
            scene.entities.push_back(item);
            gridIds.push_back(item.id);
        }
    }

    p2e::Entity m2;
    m2.id = p2e::newId();
    m2.name = "Menu2";
    m2.tag = "menu2";
    m2.transform2d = p2e::Transform2D{{0, 0}, 0, {1, 1}};
    scene.entities.push_back(m2);
    for (int row = 0; row < 2; row++) {
        p2e::Entity item;
        item.id = p2e::newId();
        item.parent = m2.id;
        item.name = "M2_" + std::to_string(row);
        item.tag = "menu2_item";
        item.transform2d = p2e::Transform2D{{400.0f, 100.0f + row * 40.0f}, 0, {1, 1}};
        item.text = p2e::Text{"OPT", 12};
        scene.entities.push_back(item);
    }

    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty());
    const auto pakMem = alignedPak(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, pakMem.data(), cooked.pak.size()) == P2E_OK);
    std::vector<Block> arena((p2e_pak_world_memory(&pak) + sizeof(Block) - 1) / sizeof(Block));
    P2eWorld w{};
    CHECK(p2e_world_init(&w, &pak, pak.header->startup_scene, arena.data(), arena.size() * sizeof(Block)) == P2E_OK);

    // Let FPS player settle and turn pitch/yaw.
    P2eInput move{};
    move.right_x = 0.5f;
    move.right_y = -0.3f;
    for (int i = 0; i < 10; i++) p2e_world_update(&w, 1.0f / 60.0f, &move);
    const std::uint32_t ePlayer = p2e_player(&w);
    const float px = w.entities[ePlayer].position[0], py = w.entities[ePlayer].position[1], pz = w.entities[ePlayer].position[2];
    const float yaw = w.player.yaw, pitch = w.player.pitch;
    CHECK(std::fabs(yaw) > 0.05f && std::fabs(pitch) > 0.05f);

    // Lock player control for menu: movement, turning, and jumping must freeze, 3D scene still renders!
    CHECK(p2e_player_control(&w) == 1);
    p2e_set_player_control(&w, 0);
    CHECK(p2e_player_control(&w) == 0);
    P2eInput menuInput{};
    menuInput.buttons = P2E_PAD_UP | P2E_PAD_CROSS;
    menuInput.left_x = 1.0f;
    menuInput.left_y = -1.0f;
    menuInput.right_x = 1.0f;
    menuInput.right_y = 1.0f;
    for (int i = 0; i < 5; i++) p2e_world_update(&w, 1.0f / 60.0f, &menuInput);
    CHECK(std::fabs(w.entities[ePlayer].position[0] - px) < 1e-6f);
    CHECK(std::fabs(w.entities[ePlayer].position[1] - py) < 1e-6f);
    CHECK(std::fabs(w.entities[ePlayer].position[2] - pz) < 1e-6f);
    CHECK(std::fabs(w.player.yaw - yaw) < 1e-6f && std::fabs(w.player.pitch - pitch) < 1e-6f);
    CHECK(w.sound_count == 0); // no jump sound
    DrawCounter live3d;
    drawCounted(w, live3d);
    CHECK(live3d.meshes >= 1); // 3D scene still rendered behind the HUD!

    // Resume player control -> player moves again.
    p2e_set_player_control(&w, 1);
    P2eInput walk{};
    walk.left_y = -1.0f;
    for (int i = 0; i < 10; i++) p2e_world_update(&w, 1.0f / 60.0f, &walk);
    CHECK(std::fabs(w.entities[ePlayer].position[0] - px) + std::fabs(w.entities[ePlayer].position[2] - pz) > 0.05f);

    // Multi-column wrap + per-tag focus restoration + sprite highlight.
    const std::uint32_t g00 = p2e_pak_entity_index(&pak, pak.header->startup_scene, gridIds[0]);
    const std::uint32_t g10 = p2e_pak_entity_index(&pak, pak.header->startup_scene, gridIds[3]);
    const std::uint32_t g12 = p2e_pak_entity_index(&pak, pak.header->startup_scene, gridIds[5]);
    const std::uint8_t hi[4] = {255, 200, 50, 255};
    const auto stepMenu = [&](std::uint32_t tag, std::uint32_t buttons) {
        w.input.buttons = buttons;
        const std::uint32_t act = p2e_ui_menu_update(&w, tag, hi);
        w.previous_buttons = buttons;
        return act;
    };
    const std::uint32_t tag1 = p2e_hash("grid_item");
    const std::uint32_t tag2 = p2e_hash("menu2_item");
    w.previous_buttons = 0;
    stepMenu(tag1, 0);
    CHECK(p2e_focused(&w) == g00);
    stepMenu(tag1, P2E_PAD_RIGHT);
    CHECK(p2e_focused(&w) == g10); // col 1, row 0
    stepMenu(tag1, P2E_PAD_UP);
    CHECK(p2e_focused(&w) == g12); // wraps to bottom of SAME column (col 1, row 2)!
    stepMenu(tag1, P2E_PAD_DOWN);
    CHECK(p2e_focused(&w) == g10); // wraps back to top of SAME column (col 1, row 0)!
    stepMenu(tag1, P2E_PAD_DOWN);
    // Hide menu1 -> focus clears; reopen menu1 -> p2e_ui_menu_update restores col 1 row 1!
    const std::uint32_t savedFocus = p2e_focused(&w);
    p2e_ui_set_panel_visible(&w, "menu1", 0);
    CHECK(p2e_focused(&w) == P2E_NONE);
    stepMenu(tag2, 0);
    const std::uint32_t m2Focus = p2e_focused(&w);
    CHECK(m2Focus != P2E_NONE && m2Focus != savedFocus);
    p2e_ui_set_panel_visible(&w, "menu1", 1);
    stepMenu(tag1, 0);
    CHECK(p2e_focused(&w) == savedFocus); // automatically restored!
    // Explicit p2e_set_focus
    p2e_set_focus(&w, g12);
    CHECK(p2e_focused(&w) == g12);
    p2e_set_focus(&w, P2E_NONE);
    CHECK(p2e_focused(&w) == P2E_NONE);
}

void testSaveSchema4And256Vars(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir / "save256", "Save 256");
    p2e::Scene scene;
    p2e::Entity e;
    e.id = p2e::newId();
    e.name = "Marker";
    e.transform2d = p2e::Transform2D{{10, 10}, 0, {1, 1}};
    scene.entities.push_back(e);
    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty());
    const auto pakMem = alignedPak(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, pakMem.data(), cooked.pak.size()) == P2E_OK);
    std::vector<Block> arena((p2e_pak_world_memory(&pak) + sizeof(Block) - 1) / sizeof(Block));
    P2eWorld w{};
    P2eGame game{};
    CHECK(p2e_world_init(&w, &pak, pak.header->startup_scene, arena.data(), arena.size() * sizeof(Block)) == P2E_OK);
    w.game = &game;

    MemoryStore store;
    const P2eStorage storage = store.storage();
    std::uint32_t at = P2E_NONE;

    // 1. Small save (only v0..v63 used): writes Schema 4 trimmed to 292 bytes (1 MC cluster!).
    game.var[0] = 111;
    game.var[63] = -222;
    CHECK(p2e_save_slot(&storage, &w, 0) == P2E_SAVE_OK);
    CHECK(store.files["slot0a.sav"].size() == 292);
    CHECK(store.files["slot0a.sav"][4] == P2E_SAVE_SCHEMA_VERSION);

    // 2. Expanded variables v64..v255 round-trip cleanly; save size grows only to highest nonzero index.
    game.var[127] = 123456;
    CHECK(p2e_save_slot(&storage, &w, 0) == P2E_SAVE_OK);
    CHECK(store.files["slot0b.sav"].size() == 36 + 128 * 4); // trimmed at 128 vars (548 B = still 1 cluster!)
    P2eGame loaded{};
    loaded.var[255] = 9999; // must be zeroed on load!
    CHECK(p2e_load_slot(&storage, &pak, 0, &loaded, &at) == P2E_SAVE_OK);
    CHECK(loaded.var[0] == 111 && loaded.var[63] == -222 && loaded.var[127] == 123456 && loaded.var[255] == 0);

    // 3. Full 256 variables (v255 nonzero): 1,060 bytes (2 clusters), round-trips cleanly.
    game.var[255] = -77777;
    CHECK(p2e_save_slot(&storage, &w, 0) == P2E_SAVE_OK);
    CHECK(store.files["slot0a.sav"].size() == 36 + 256 * 4);
    loaded = {};
    CHECK(p2e_load_slot(&storage, &pak, 0, &loaded, &at) == P2E_SAVE_OK);
    CHECK(loaded.var[127] == 123456 && loaded.var[255] == -77777);

    // 4. Backward compatibility: legacy Schema 3 save (64 vars) loads cleanly and zero-extends v64..v255.
    std::vector<std::uint8_t> s3(292, 0);
    const std::uint32_t gid = pak.header->game_id;
    const std::uint64_t sid = pak.entries[pak.header->startup_scene].asset_id;
    s3[0] = 'P'; s3[1] = '2'; s3[2] = 'S'; s3[3] = 'V';
    s3[4] = 3; // schema 3
    for (int i = 0; i < 4; i++) s3[8 + i] = static_cast<std::uint8_t>(gid >> (8 * i));
    s3[12] = 1; // sequence 1
    for (int i = 0; i < 8; i++) s3[16 + i] = static_cast<std::uint8_t>(sid >> (8 * i));
    s3[24] = 4; s3[25] = 1; // payload 260
    s3[32] = 1; s3[34] = 0; s3[35] = 1; // VARIABLES, 256 bytes
    s3[36] = 77; // var[0] = 77
    seal(s3);
    store.files.clear();
    store.files["slot2a.sav"] = s3;
    loaded.var[200] = 555;
    CHECK(p2e_load_slot(&storage, &pak, 2, &loaded, &at) == P2E_SAVE_OK);
    CHECK(loaded.var[0] == 77 && loaded.var[200] == 0);

    // 5. Malformed Schema 4 variable record length (> 4 * P2E_VARS or < 256 or unaligned) is rejected.
    auto bad = store.files["slot2a.sav"];
    bad[4] = 4;
    bad[34] = 4; bad[35] = 4; // 1028 bytes > 1024
    seal(bad);
    store.files["slot2a.sav"] = bad;
    CHECK(p2e_load_slot(&storage, &pak, 2, &loaded, &at) == P2E_SAVE_CORRUPT);
}

} // namespace

void uiTests(const fs::path& dir)
{
    testBindingsPanelsAndBars(dir);
    testFocusMultiColumnAndFpsLock(dir);
    testSaveSchema4And256Vars(dir);
}
