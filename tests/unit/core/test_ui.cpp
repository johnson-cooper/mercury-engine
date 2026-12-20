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

extern "C" std::size_t p2e_ui_memory(void);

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

    // Capacity bound test: filling all P2E_UI_BINDINGS (256) succeeds; 257th fails cleanly.
    p2e_ui_clear(&w);
    CHECK(p2e_ui_binding_count(&w) == 0u);
    for (unsigned i = 0; i < P2E_UI_BINDINGS; i++) {
        const std::string key = "k" + std::to_string(i);
        CHECK(p2e_ui_set_int(&w, key.c_str(), static_cast<std::int32_t>(i)) == 1);
    }
    CHECK(p2e_ui_binding_count(&w) == P2E_UI_BINDINGS);
    CHECK(p2e_ui_set_int(&w, "overflow_key", 1) == 0);
    CHECK(p2e_ui_binding_count(&w) == P2E_UI_BINDINGS);
    // Updating an existing key (including index 0 and index 255) still works when full.
    CHECK(p2e_ui_set_int(&w, "k0", 1234) == 1);
    CHECK(p2e_ui_get_int(&w, "k0", &gotInt) == 1 && gotInt == 1234);
    const std::string lastKey = "k" + std::to_string(P2E_UI_BINDINGS - 1u);
    CHECK(p2e_ui_set_int(&w, lastKey.c_str(), 5678) == 1);
    CHECK(p2e_ui_get_int(&w, lastKey.c_str(), &gotInt) == 1 && gotInt == 5678);
    CHECK(p2e_ui_binding_count(&w) == P2E_UI_BINDINGS);
}

void testLifecycleCollisionsBarsAndFocus16(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir / "ui-cap", "UI Capacity");

    // Global HUD scene with a text widget reading {ui:dyn.v}
    p2e::Scene hud;
    p2e::Entity hudText;
    hudText.id = p2e::newId();
    hudText.name = "HudVal";
    hudText.tag = "hud_val";
    hudText.transform2d = p2e::Transform2D{{10, 10}, 0, {1, 1}};
    hudText.text = p2e::Text{"V={ui:dyn.v}", 12};
    hud.entities.push_back(hudText);

    // Scene 1: 33 bar sprites (for 32 simultaneous + 1 overflow) + 17 menu focus groups (2 items each).
    p2e::Scene scene1;
    std::vector<p2e::Id> barIds;
    for (int i = 0; i < 33; i++) {
        p2e::Entity b;
        b.id = p2e::newId();
        b.name = "Bar" + std::to_string(i);
        b.tag = (i == 31) ? "hidden_bar" : "ui_bar";
        b.enabled = (i != 31); // bar 31 starts hidden to verify hidden bars emit 0 quads
        b.transform2d = p2e::Transform2D{{100.0f, 10.0f + i * 10.0f}, 0, {1, 1}};
        b.sprite = p2e::SpriteRenderer{0, {80, 6}, {0, 200, 100, 255}, 5, true};
        scene1.entities.push_back(b);
        barIds.push_back(b.id);
    }

    std::vector<p2e::Id> menuRoots;
    std::vector<std::pair<p2e::Id, p2e::Id>> menuItems;
    for (int g = 0; g < 17; g++) {
        p2e::Entity root;
        root.id = p2e::newId();
        root.name = "MRoot" + std::to_string(g);
        root.tag = "mroot_" + std::to_string(g);
        root.transform2d = p2e::Transform2D{{0, 0}, 0, {1, 1}};
        scene1.entities.push_back(root);
        menuRoots.push_back(root.id);

        p2e::Entity a;
        a.id = p2e::newId();
        a.parent = root.id;
        a.name = "ItemA_" + std::to_string(g);
        a.tag = "mtag_" + std::to_string(g);
        a.transform2d = p2e::Transform2D{{20.0f + g * 20.0f, 60.0f}, 0, {1, 1}};
        a.text = p2e::Text{"A", 10};
        scene1.entities.push_back(a);

        p2e::Entity b;
        b.id = p2e::newId();
        b.parent = root.id;
        b.name = "ItemB_" + std::to_string(g);
        b.tag = "mtag_" + std::to_string(g);
        b.transform2d = p2e::Transform2D{{20.0f + g * 20.0f, 100.0f}, 0, {1, 1}};
        b.text = p2e::Text{"B", 10};
        scene1.entities.push_back(b);
        menuItems.push_back({a.id, b.id});
    }

    // Scene 2 (fewer entities) to test scene transitions & stale entity safety with Global HUD.
    p2e::Scene scene2;
    p2e::Entity marker;
    marker.id = p2e::newId();
    marker.name = "Scene2Marker";
    marker.transform2d = p2e::Transform2D{{10, 40}, 0, {1, 1}};
    scene2.entities.push_back(marker);

    // Save scenes + Global HUD into project and cook (with a portal trigger so s2 is included).
    const std::string hudPath = "scenes/hud.p2scene";
    const std::string s1Path = "scenes/s1.p2scene";
    const std::string s2Path = "scenes/s2.p2scene";
    p2e::Entity portal;
    portal.id = p2e::newId();
    portal.name = "ToS2";
    portal.transform2d = p2e::Transform2D{{0, 0}, 0, {1, 1}};
    p2e::Trigger trig{};
    trig.kind = p2e::TriggerKind::Goal;
    trig.scene = s2Path;
    portal.trigger = trig;
    scene1.entities.push_back(portal);

    project.hudScene = hudPath;
    project.startupScene = s1Path;
    p2e::saveScene(project, hud, hudPath);
    p2e::saveScene(project, scene1, s1Path);
    p2e::saveScene(project, scene2, s2Path);
    p2e::saveProject(project);

    const p2e::CookResult cooked = p2e::cook(project, scene1);
    CHECK(cooked.blockers.empty());
    const auto pakMem = alignedPak(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, pakMem.data(), cooked.pak.size()) == P2E_OK);
    std::vector<Block> arena((p2e_pak_world_memory(&pak) + sizeof(Block) - 1) / sizeof(Block));
    P2eWorld w{};
    P2eGame game{};
    CHECK(p2e_world_init(&w, &pak, pak.header->startup_scene, arena.data(), arena.size() * sizeof(Block)) == P2E_OK);
    w.game = &game;

    // Preserve persistent variables across UI operations (hard requirement: P2E_VARS == 256 untouched).
    static_assert(P2E_VARS == 256u, "P2E_VARS must remain 256");
    static_assert(P2E_SCRIPT_STATE_BYTES == 64u, "P2E_SCRIPT_STATE_BYTES must remain 64");
    static_assert(P2E_UI_BINDINGS == 256u, "P2E_UI_BINDINGS expected 256");
    static_assert(P2E_UI_BARS == 32u, "P2E_UI_BARS expected 32");
    static_assert(P2E_UI_FOCUS_SLOTS == 16u, "P2E_UI_FOCUS_SLOTS expected 16");
    p2e_set_var(&w, 0, 12345);
    p2e_set_var(&w, 255, -98765);

    // 1. Boundary & removal tests: fill 0..255, remove first, middle, last, missing, invalid; reuse freed slots.
    CHECK(p2e_ui_remove_binding(&w, nullptr) == 0);
    CHECK(p2e_ui_remove_binding(&w, "") == 0);
    CHECK(p2e_ui_remove_binding_id(&w, 0u) == 0);
    CHECK(p2e_ui_remove_binding(&w, "missing") == 0);
    CHECK(p2e_ui_set_int(&w, nullptr, 1) == 0);
    CHECK(p2e_ui_set_int(&w, "", 1) == 0);
    CHECK(p2e_ui_set_int_id(&w, 0u, 1) == 0);

    for (unsigned i = 0; i < P2E_UI_BINDINGS; i++) {
        const std::string k = "b" + std::to_string(i);
        CHECK(p2e_ui_set_int(&w, k.c_str(), static_cast<std::int32_t>(i * 3u)) == 1);
    }
    CHECK(p2e_ui_binding_count(&w) == 256u);
    CHECK(p2e_ui_has_binding(&w, "b0") == 1 && p2e_ui_has_binding(&w, "b255") == 1);
    CHECK(p2e_ui_set_int(&w, "b256", 999) == 0); // 257th rejected when full

    // Remove first, middle, last
    CHECK(p2e_ui_remove_binding(&w, "b0") == 1);
    CHECK(p2e_ui_remove_binding(&w, "b128") == 1);
    CHECK(p2e_ui_remove_binding(&w, "b255") == 1);
    CHECK(p2e_ui_remove_binding(&w, "b0") == 0); // already removed
    CHECK(p2e_ui_binding_count(&w) == 253u);
    CHECK(p2e_ui_has_binding(&w, "b0") == 0 && p2e_ui_has_binding(&w, "b128") == 0 && p2e_ui_has_binding(&w, "b255") == 0);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "b128"), "") == 0);
    // Verify all other 253 bindings remain completely intact.
    for (unsigned i = 0; i < P2E_UI_BINDINGS; i++) {
        if (i == 0u || i == 128u || i == 255u) continue;
        const std::string k = "b" + std::to_string(i);
        std::int32_t v = -1;
        CHECK(p2e_ui_get_int(&w, k.c_str(), &v) == 1 && v == static_cast<std::int32_t>(i * 3u));
    }
    // Reuse the 3 freed slots
    CHECK(p2e_ui_set_int(&w, "reuse0", 10) == 1);
    CHECK(p2e_ui_set_int(&w, "reuse1", 20) == 1);
    CHECK(p2e_ui_set_int(&w, "reuse2", 30) == 1);
    CHECK(p2e_ui_binding_count(&w) == 256u);
    CHECK(p2e_ui_set_int(&w, "reuse3", 40) == 0); // full again

    // 2. Repeated create/remove cycles (500 cycles x 32 keys = 16,000 creates+removes): zero leaks!
    p2e_ui_clear(&w);
    for (int cycle = 0; cycle < 500; cycle++) {
        for (int i = 0; i < 32; i++) {
            const std::uint32_t key = static_cast<std::uint32_t>(cycle * 37 + i + 1);
            CHECK(p2e_ui_set_int_id(&w, key, cycle + i) == 1);
        }
        CHECK(p2e_ui_binding_count(&w) == 32u);
        for (int i = 0; i < 32; i++) {
            const std::uint32_t key = static_cast<std::uint32_t>(cycle * 37 + i + 1);
            CHECK(p2e_ui_remove_binding_id(&w, key) == 1);
        }
        CHECK(p2e_ui_binding_count(&w) == 0u);
    }

    // 3. Hash collision & backward-shift wrap-around deletion integrity.
    // Find 4 distinct keys that hash to bucket 511 and 2 keys that hash to bucket 0 (forcing wrap-around!).
    auto bucketOf = [](std::uint32_t key) -> std::uint32_t {
        std::uint32_t h = key;
        h ^= h >> 16;
        h *= 0x7feb352du;
        h ^= h >> 15;
        return h & 511u;
    };
    std::vector<std::uint32_t> b511, b0;
    for (std::uint32_t k = 1u; k < 200000u && (b511.size() < 4 || b0.size() < 2); k++) {
        const std::uint32_t bk = bucketOf(k);
        if (bk == 511u && b511.size() < 4) b511.push_back(k);
        else if (bk == 0u && b0.size() < 2) b0.push_back(k);
    }
    CHECK(b511.size() == 4 && b0.size() == 2);
    // Insert interleaved chain wrapping across bucket 511 -> 0 -> 1 -> 2 -> 3 -> 4.
    CHECK(p2e_ui_set_int_id(&w, b511[0], 100) == 1);
    CHECK(p2e_ui_set_int_id(&w, b0[0], 200) == 1);
    CHECK(p2e_ui_set_int_id(&w, b511[1], 101) == 1);
    CHECK(p2e_ui_set_int_id(&w, b511[2], 102) == 1);
    CHECK(p2e_ui_set_int_id(&w, b0[1], 201) == 1);
    CHECK(p2e_ui_set_int_id(&w, b511[3], 103) == 1);
    // Remove head of chain (at bucket 511): b511[1..3] must shift backward across wrap boundary, while b0[0] stays at 0!
    CHECK(p2e_ui_remove_binding_id(&w, b511[0]) == 1);
    CHECK(p2e_ui_has_binding_id(&w, b511[0]) == 0);
    CHECK(std::strcmp(p2e_ui_get_text_id(&w, b0[0]), "200") == 0);
    CHECK(std::strcmp(p2e_ui_get_text_id(&w, b511[1]), "101") == 0);
    CHECK(std::strcmp(p2e_ui_get_text_id(&w, b511[2]), "102") == 0);
    CHECK(std::strcmp(p2e_ui_get_text_id(&w, b0[1]), "201") == 0);
    CHECK(std::strcmp(p2e_ui_get_text_id(&w, b511[3]), "103") == 0);
    // Remove b0[0] and b511[2], verify remaining 3 still intact.
    CHECK(p2e_ui_remove_binding_id(&w, b0[0]) == 1);
    CHECK(p2e_ui_remove_binding_id(&w, b511[2]) == 1);
    CHECK(std::strcmp(p2e_ui_get_text_id(&w, b511[1]), "101") == 0);
    CHECK(std::strcmp(p2e_ui_get_text_id(&w, b0[1]), "201") == 0);
    CHECK(std::strcmp(p2e_ui_get_text_id(&w, b511[3]), "103") == 0);
    CHECK(p2e_ui_binding_count(&w) == 3u);

    // 4. Binding groups (automatic dot-prefix & explicit active group) + Text rendering after removal.
    p2e_ui_clear(&w);
    CHECK(p2e_ui_set_text(&w, "dyn.v", "GOLD") == 1);
    CHECK(p2e_ui_set_int(&w, "dyn.cost", 50) == 1);
    CHECK(p2e_ui_set_text(&w, "hud.keep", "ALIVE") == 1);
    p2e_ui_set_group(&w, "shop");
    CHECK(p2e_ui_set_int(&w, "plain_slot", 7) == 1);
    CHECK(p2e_ui_set_int_id(&w, p2e_hash("shop_id_key"), 9) == 1);
    p2e_ui_set_group(&w, nullptr);
    CHECK(p2e_ui_binding_count(&w) == 5u);

    // Clear "dyn" group (automatic dot-prefix) -> removes dyn.v & dyn.cost, leaves hud.keep and shop group!
    CHECK(p2e_ui_clear_group(&w, "dyn") == 2);
    CHECK(p2e_ui_binding_count(&w) == 3u);
    CHECK(p2e_ui_has_binding(&w, "dyn.v") == 0 && p2e_ui_has_binding(&w, "hud.keep") == 1);
    CHECK(std::strcmp(p2e_ui_get_text(&w, "dyn.v"), "") == 0);
    // Clear "shop" group (explicit scope) -> removes plain_slot & shop_id_key, leaves hud.keep!
    CHECK(p2e_ui_clear_group(&w, "shop") == 2);
    CHECK(p2e_ui_binding_count(&w) == 1u && p2e_ui_has_binding(&w, "hud.keep") == 1);
    // Invalid/empty group clear does nothing.
    CHECK(p2e_ui_clear_group(&w, nullptr) == 0);
    CHECK(p2e_ui_clear_group(&w, "") == 0);
    CHECK(p2e_ui_clear_group_id(&w, 0u) == 0);
    CHECK(p2e_ui_binding_count(&w) == 1u);

    // 5. 32 simultaneous progress-bar bindings, rebinding without duplicates, unbinding, removed-key re-sync, hidden bar skip.
    p2e_ui_clear(&w);
    std::vector<std::uint32_t> barEnts;
    for (const auto id : barIds) barEnts.push_back(p2e_pak_entity_index(&pak, pak.header->startup_scene, id));
    for (unsigned i = 0; i < P2E_UI_BARS; i++) {
        const std::string k = "bar.p" + std::to_string(i);
        CHECK(p2e_ui_bind_bar(&w, barEnts[i], k.c_str()) == 1);
        CHECK(p2e_ui_set_progress(&w, k.c_str(), static_cast<float>(i + 1u) / static_cast<float>(P2E_UI_BARS)) == 1);
    }
    // 33rd distinct bar fails cleanly (capacity 32).
    CHECK(p2e_ui_bind_bar(&w, barEnts[32], "bar.extra") == 0);
    // Rebinding an existing bar does NOT consume a new slot and updates immediately.
    CHECK(p2e_ui_bind_bar(&w, barEnts[0], "bar.p15") == 1);
    CHECK(std::fabs(w.entities[barEnts[0]].scale[0] - 16.0f / 32.0f) < 1e-5f);
    // Unbinding barEnts[0] frees a slot so barEnts[32] can bind!
    CHECK(p2e_ui_unbind_bar(&w, barEnts[0]) == 1);
    CHECK(p2e_ui_unbind_bar(&w, barEnts[0]) == 0); // already unbound
    CHECK(p2e_ui_bind_bar(&w, barEnts[32], "bar.extra") == 1);
    CHECK(p2e_ui_set_progress(&w, "bar.extra", 0.25f) == 1);
    CHECK(std::fabs(w.entities[barEnts[32]].scale[0] - 0.25f) < 1e-5f);
    // Removing a bound key keeps bar safe; re-creating with same value (0.25f) re-syncs geometry!
    w.entities[barEnts[32]].scale[0] = 99.0f; // tamper to verify re-sync writes it back
    CHECK(p2e_ui_remove_binding(&w, "bar.extra") == 1);
    CHECK(p2e_ui_set_progress(&w, "bar.extra", 0.25f) == 1);
    CHECK(std::fabs(w.entities[barEnts[32]].scale[0] - 0.25f) < 1e-5f);
    // Invalid entity indices rejected safely.
    CHECK(p2e_ui_bind_bar(&w, 99999u, "bar.extra") == 0);
    CHECK(p2e_ui_set_bar(&w, 99999u, 0.5f) == 0);
    // Hidden bar (barEnts[31]) emits 0 quads when drawn.
    CHECK(!p2e_visible(&w, barEnts[31]));
    p2e_world_transforms(&w);
    DrawCounter dcBars0, dcBars1;
    drawCounted(w, dcBars0);
    p2e_set_visible(&w, barEnts[31], 1);
    p2e_world_transforms(&w);
    drawCounted(w, dcBars1);
    CHECK(dcBars1.quads == dcBars0.quads + 1);

    // 6. 16 independent focus groups + focus restoration after hide + clearing + stale/disabled fallback.
    const std::uint8_t hi[4] = {255, 255, 0, 255};
    auto stepTag = [&](std::uint32_t tag, std::uint32_t btn) {
        w.input.buttons = btn;
        const std::uint32_t act = p2e_ui_menu_update(&w, tag, hi);
        w.previous_buttons = btn;
        return act;
    };
    w.previous_buttons = 0;
    for (int g = 0; g < 16; g++) {
        const std::uint32_t tag = p2e_hash(("mtag_" + std::to_string(g)).c_str());
        const std::uint32_t eA = p2e_pak_entity_index(&pak, pak.header->startup_scene, menuItems[g].first);
        const std::uint32_t eB = p2e_pak_entity_index(&pak, pak.header->startup_scene, menuItems[g].second);
        stepTag(tag, 0);
        CHECK(p2e_focused(&w) == eA);
        stepTag(tag, P2E_PAD_DOWN);
        CHECK(p2e_focused(&w) == eB);
        // Hide panel root
        p2e_ui_set_panel_visible(&w, ("mroot_" + std::to_string(g)).c_str(), 0);
    }
    // Reopen all 16 in reverse order: every single one must restore its ItemB!
    for (int g = 15; g >= 0; g--) {
        const std::uint32_t tag = p2e_hash(("mtag_" + std::to_string(g)).c_str());
        const std::uint32_t eB = p2e_pak_entity_index(&pak, pak.header->startup_scene, menuItems[g].second);
        p2e_ui_set_panel_visible(&w, ("mroot_" + std::to_string(g)).c_str(), 1);
        stepTag(tag, 0);
        CHECK(p2e_focused(&w) == eB);
    }
    // Disable ItemB in group 0: reopening must NOT restore disabled ItemB; falls back safely to ItemA!
    const std::uint32_t e0A = p2e_pak_entity_index(&pak, pak.header->startup_scene, menuItems[0].first);
    const std::uint32_t e0B = p2e_pak_entity_index(&pak, pak.header->startup_scene, menuItems[0].second);
    p2e_set_visible(&w, e0B, 0);
    p2e_set_focus(&w, P2E_NONE);
    stepTag(p2e_hash("mtag_0"), 0);
    CHECK(p2e_focused(&w) == e0A);
    // Clear group 0's focus slot so 17th group (mtag_16) can claim it!
    p2e_ui_clear_focus(&w, p2e_hash("mtag_0"));
    const std::uint32_t tag16 = p2e_hash("mtag_16");
    const std::uint32_t e16B = p2e_pak_entity_index(&pak, pak.header->startup_scene, menuItems[16].second);
    stepTag(tag16, 0);
    stepTag(tag16, P2E_PAD_DOWN);
    CHECK(p2e_focused(&w) == e16B);
    p2e_ui_set_panel_visible(&w, "mroot_16", 0);
    p2e_ui_set_panel_visible(&w, "mroot_16", 1);
    stepTag(tag16, 0);
    CHECK(p2e_focused(&w) == e16B);

    // 7. Persistent variables are completely untouched by all UI operations & p2e_ui_clear.
    p2e_ui_clear(&w);
    CHECK(p2e_var(&w, 0) == 12345 && p2e_var(&w, 255) == -98765);

    // 8. Scene transition to scene2 (with Global HUD): old bars/focus/bindings cleanly reset, persistent vars intact.
    std::uint32_t s2Entry = P2E_NONE;
    for (std::uint32_t i = 0; i < pak.header->asset_count; i++) {
        if (pak.entries[i].type == P2E_ASSET_SCENE && i != pak.header->startup_scene) {
            if (p2e_pak_entity_index(&pak, i, marker.id) != P2E_NONE) {
                s2Entry = i;
                break;
            }
        }
    }
    CHECK(s2Entry != P2E_NONE);
    CHECK(p2e_world_init(&w, &pak, s2Entry, arena.data(), arena.size() * sizeof(Block)) == P2E_OK);
    w.game = &game;
    CHECK(p2e_ui_binding_count(&w) == 0u);
    CHECK(p2e_var(&w, 0) == 12345 && p2e_var(&w, 255) == -98765);
    // Global HUD entity exists in scene 2 and renders {ui:dyn.v}.
    CHECK(p2e_find(&w, p2e_hash("hud_val"), P2E_NONE) != P2E_NONE);
    CHECK(p2e_ui_set_text(&w, "dyn.v", "OK") == 1);
    p2e_world_transforms(&w);
    DrawCounter dcS2;
    drawCounted(w, dcS2);
    CHECK(dcS2.quads == 4); // "V=OK"

    // 9. Benchmarks: 64 / 128 / 256 bindings, 32 bars, 16 focus groups.
    const auto benchBindings = [&](unsigned count) {
        p2e_ui_clear(&w);
        std::vector<std::uint32_t> keys(count);
        for (unsigned i = 0; i < count; i++) {
            const std::string name = "bench.k" + std::to_string(i);
            keys[i] = p2e_hash(name.c_str());
            CHECK(p2e_ui_set_int_id(&w, keys[i], static_cast<std::int32_t>(i)) == 1);
        }
        const auto t0 = std::chrono::steady_clock::now();
        std::size_t sink = 0;
        for (int r = 0; r < 1000; r++) {
            for (unsigned i = 0; i < count; i++) sink += p2e_ui_get_text_id(&w, keys[i])[0];
        }
        const auto t1 = std::chrono::steady_clock::now();
        for (int r = 0; r < 1000; r++) {
            for (unsigned i = 0; i < count; i++) p2e_ui_set_int_id(&w, keys[i], static_cast<std::int32_t>(i));
        }
        const auto t2 = std::chrono::steady_clock::now();
        for (int r = 0; r < 200; r++) {
            for (unsigned i = 0; i < count; i++) p2e_ui_set_int_id(&w, keys[i], static_cast<std::int32_t>(i + r + 1));
        }
        const auto t3 = std::chrono::steady_clock::now();
        const double lookupNs = static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count()) /
                                static_cast<double>(1000.0 * count);
        const double unchangedNs = static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count()) /
                                   static_cast<double>(1000.0 * count);
        const double changedNs = static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(t3 - t2).count()) /
                                 static_cast<double>(200.0 * count);
        CHECK(sink > 0);
        std::printf("ui_bench[%3u]: lookup=%.1f ns/op, unchanged=%.1f ns/op, changed=%.1f ns/op\n",
                    count, lookupNs, unchangedNs, changedNs);
    };
    benchBindings(64u);
    benchBindings(128u);
    benchBindings(256u);

    // Re-init scene 1 to benchmark 32 bars + 16 focus groups.
    CHECK(p2e_world_init(&w, &pak, pak.header->startup_scene, arena.data(), arena.size() * sizeof(Block)) == P2E_OK);
    std::vector<std::uint32_t> barKeys(P2E_UI_BARS);
    for (unsigned i = 0; i < P2E_UI_BARS; i++) {
        barKeys[i] = p2e_hash(("bb." + std::to_string(i)).c_str());
        CHECK(p2e_ui_bind_bar_id(&w, barEnts[i], barKeys[i]) == 1);
    }
    const auto tb0 = std::chrono::steady_clock::now();
    for (int r = 0; r < 1000; r++) {
        const float p = static_cast<float>(r % 100) / 100.0f;
        for (unsigned i = 0; i < P2E_UI_BARS; i++) p2e_ui_set_progress_id(&w, barKeys[i], p);
    }
    const auto tb1 = std::chrono::steady_clock::now();
    const auto barsUs = std::chrono::duration_cast<std::chrono::microseconds>(tb1 - tb0).count();

    std::vector<std::uint32_t> focusTags(P2E_UI_FOCUS_SLOTS);
    for (unsigned g = 0; g < P2E_UI_FOCUS_SLOTS; g++)
        focusTags[g] = p2e_hash(("mtag_" + std::to_string(g)).c_str());
    const auto tf0 = std::chrono::steady_clock::now();
    for (int r = 0; r < 1000; r++) {
        for (unsigned g = 0; g < P2E_UI_FOCUS_SLOTS; g++) p2e_ui_menu_update(&w, focusTags[g], hi);
    }
    const auto tf1 = std::chrono::steady_clock::now();
    const auto focusUs = std::chrono::duration_cast<std::chrono::microseconds>(tf1 - tf0).count();
    std::printf("ui_bench_ext: 32_bars_x1k=%lld us, 16_focus_x1k=%lld us, P2eUi=%zu B, P2eGame=%zu B, P2eWorld=%zu B, world_arena=%zu B\n",
                static_cast<long long>(barsUs), static_cast<long long>(focusUs), p2e_ui_memory(), sizeof(P2eGame),
                sizeof(P2eWorld), p2e_world_memory(&pak, pak.header->startup_scene));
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
    testLifecycleCollisionsBarsAndFocus16(dir);
    testFocusMultiColumnAndFpsLock(dir);
    testSaveSchema4And256Vars(dir);
}
