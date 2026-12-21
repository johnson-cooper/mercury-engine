// The editor's themes, window layouts and interface settings, without a window.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include "jobs.hpp"
#include "layout.hpp"

namespace fs = std::filesystem;
using namespace p2e;

static int failures = 0;
#define CHECK(condition)                                                            \
    do {                                                                            \
        if (!(condition)) {                                                         \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition);         \
            failures++;                                                             \
        }                                                                           \
    } while (0)

template <class F> static bool throws(F f)
{
    try {
        f();
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

static void settings(const fs::path& dir)
{
    CHECK(loadUiSettings(dir).theme == Theme::Graphite); // no file yet
    UiSettings s;
    s.theme = Theme::Light;
    s.show[kBudget] = false;
    s.toolbar = false;
    s.layout = "Large viewport";
    saveUiSettings(dir, s);
    const UiSettings back = loadUiSettings(dir);
    CHECK(back.theme == Theme::Light);
    CHECK(!back.show[kBudget] && back.show[kViewport]);
    CHECK(!back.toolbar && back.statusBar);
    CHECK(back.layout == "Large viewport");

    std::ofstream(dir / "ui.txt") << "theme nonsense\npanels 10\nnot a setting\n";
    const UiSettings damaged = loadUiSettings(dir);
    CHECK(damaged.theme == Theme::Graphite);
    CHECK(damaged.show[kBudget] && damaged.show[kHierarchy]);
}

static void layouts(const fs::path& dir)
{
    CHECK(validLayoutName("Level design 2"));
    for (const char* bad : {"", " x", "x ", "../up", "a/b", "a\\b", "c:", "dot.name"}) CHECK(!validLayoutName(bad));
    CHECK(!validLayoutName(std::string(41, 'a')));

    bool show[kPanelCount] = {true, true, true, true, true, true, true};
    show[kConsole] = false;
    saveLayout(dir, "Mine", show);
    saveLayout(dir, "Another", show);
    const auto names = savedLayouts(dir);
    CHECK(names.size() == 2 && names[0] == "Another" && names[1] == "Mine");

    bool loaded[kPanelCount] = {true, true, true, true, true, true, true};
    loadLayout(dir, "Mine", loaded);
    CHECK(!loaded[kConsole] && loaded[kAssets]);

    CHECK(throws([&] { saveLayout(dir, "../escape", show); }));
    CHECK(throws([&] { saveLayout({}, "Mine", show); }));
    CHECK(throws([&] { loadLayout(dir, "Missing", loaded); }));
    std::ofstream(dir / "layouts" / "Broken.layout") << "garbage";
    CHECK(throws([&] { loadLayout(dir, "Broken", loaded); }));

    deleteLayout(dir, "Another");
    deleteLayout(dir, "Broken");
    CHECK(savedLayouts(dir).size() == 1);
}

// Where each panel is drawn after a few frames of the docked editor.
static std::array<ImVec2, kPanelCount> frames(bool (&show)[kPanelCount], const LayoutPreset* preset)
{
    std::array<ImVec2, kPanelCount> places{};
    for (int frame = 0; frame < 4; frame++) {
        ImGui::NewFrame();
        const ImGuiID dockspace = ImGui::GetID("dock");
        if (preset && !frame) buildLayout(dockspace, *preset, show);
        ImGui::DockSpaceOverViewport(dockspace, ImGui::GetMainViewport());
        for (int i = 0; i < kPanelCount; i++) {
            places[static_cast<std::size_t>(i)] = ImVec2(-1, -1);
            if (!show[i]) continue;
            ImGui::Begin(panelName(i));
            places[static_cast<std::size_t>(i)] = ImGui::GetWindowPos();
            ImGui::End();
        }
        ImGui::Render();
    }
    return places;
}

static bool same(const std::array<ImVec2, kPanelCount>& a, const std::array<ImVec2, kPanelCount>& b)
{
    for (std::size_t i = 0; i < a.size(); i++)
        if (a[i].x != b[i].x || a[i].y != b[i].y) return false;
    return true;
}

// A saved arrangement must put the panels back where they were.
static void docking(const fs::path& dir)
{
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures; // nothing is drawn
    io.DisplaySize = ImVec2(1280, 800);
    io.DeltaTime = 1.0f / 60.0f;

    bool show[kPanelCount];
    const LayoutPreset first = LayoutPreset::Outliner, other = LayoutPreset::Profiling;
    const auto outliner = frames(show, &first);
    CHECK(outliner[kHierarchy].x > outliner[kViewport].x); // on the right
    saveLayout(dir, "Kept", show);
    const auto profiling = frames(show, &other);
    CHECK(!same(outliner, profiling));
    loadLayout(dir, "Kept", show);
    CHECK(same(outliner, frames(show, nullptr)));

    // Which panels are hidden comes back too.
    const LayoutPreset large = LayoutPreset::Viewport;
    frames(show, &large);
    CHECK(!show[kBudget]);
    saveLayout(dir, "Large", show);
    frames(show, &first);
    CHECK(show[kBudget]);
    loadLayout(dir, "Large", show);
    CHECK(!show[kBudget]);
}

static void themes()
{
    for (int i = 0; i < kThemeCount; i++) {
        const auto theme = static_cast<Theme>(i);
        CHECK(themeFromKey(themeKey(theme)) == theme);
        applyTheme(theme, 1.0f);
        const float padding = ImGui::GetStyle().FramePadding.x;
        applyTheme(theme, 2.0f);
        applyTheme(theme, 2.0f); // switching again must not scale twice
        CHECK(ImGui::GetStyle().FramePadding.x == padding * 2);
        // Text must stand out from the panel behind it.
        const ImVec4 text = ImGui::GetStyleColorVec4(ImGuiCol_Text), panel = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
        const float contrast = (text.x + text.y + text.z - panel.x - panel.y - panel.z) / 3;
        CHECK(contrast > 0.5f || contrast < -0.5f);
    }
    for (int i = 0; i < kPresetCount; i++) {
        LayoutPreset back{};
        CHECK(presetFromKey(presetKey(static_cast<LayoutPreset>(i)), back) && back == static_cast<LayoutPreset>(i));
    }
    LayoutPreset unused{};
    CHECK(!presetFromKey("nope", unused));
}

// Programs run one at a time, in order, and report how they ended.
static void jobs(const fs::path& dir)
{
    Jobs queue;
    std::vector<std::string> said;
    std::string results;
    const auto log = [&](const std::string& line) { said.push_back(line); };
    const std::string cmake = P2E_CMAKE_COMMAND;
    const auto add = [&](const std::string& name, std::vector<std::string> args) {
        CHECK(queue.add({name, std::move(args), dir, [&results, name](bool ok) { results += name + (ok ? "+" : "-"); }}));
    };
    add("echo", {cmake, "-E", "echo", "a b", "c\"d", "e&f"});
    add("false", {cmake, "-E", "false"});
    add("none", {"mercury-no-such-program"});
    for (int i = 0; queue.busy() && i < 2000; i++) {
        queue.poll(log);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(results == "echo+false-none-");
    CHECK(std::find(said.begin(), said.end(), "  a b c\"d e&f") != said.end()); // no shell read the arguments

    add("slow", {cmake, "-E", "sleep", "30"});
    queue.poll(log);
    queue.cancel(log);
    CHECK(!queue.busy() && results == "echo+false-none-");
}

static void inspectorIdIsolation()
{
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1280, 800);
    io.DeltaTime = 1.0f / 60.0f;

    const std::uint64_t idA = 0x1111222233334444ull;
    const std::uint64_t idB = 0x5555666677778888ull;
    std::string textA = "Alpha";
    std::string textB = "Beta";

    ImVec2 boxCenter{};
    const auto drawEntityText = [&](std::uint64_t id, std::string& value) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(20, 20), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(400, 200), ImGuiCond_Always);
        ImGui::Begin("InspectorTest");
        ImGui::PushID("entity_props");
        ImGui::PushID(static_cast<int>(id));
        ImGui::PushID(static_cast<int>(id >> 32));
        ImGui::InputTextMultiline("Text##value", &value, ImVec2(200, 80));
        const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        boxCenter = ImVec2((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
        ImGui::PopID();
        ImGui::PopID();
        ImGui::PopID();
        ImGui::End();
        ImGui::Render();
    };

    // Frame 1: lay out Entity A's text box; Frame 2-3: click inside it to activate; Frame 4: type '!'.
    drawEntityText(idA, textA);
    io.AddMousePosEvent(boxCenter.x, boxCenter.y);
    io.AddMouseButtonEvent(0, true);
    drawEntityText(idA, textA);
    io.AddMouseButtonEvent(0, false);
    drawEntityText(idA, textA);
    io.AddInputCharacter('!');
    drawEntityText(idA, textA);
    CHECK(textA.find('!') != std::string::npos);

    // Switch directly to Entity B while Entity A's widget was active (both with and without ClearActiveID).
    ImGui::ClearActiveID();
    drawEntityText(idB, textB);
    CHECK(textB == "Beta");

    // Now switch back to Entity A, click inside it, type '?', and switch directly to Entity C WITHOUT ClearActiveID:
    // distinct 64-bit entity IDs still prevent Entity A's edit buffer from overwriting Entity C.
    std::string textC = "Gamma";
    drawEntityText(idA, textA);
    io.AddMouseButtonEvent(0, true);
    drawEntityText(idA, textA);
    io.AddMouseButtonEvent(0, false);
    drawEntityText(idA, textA);
    io.AddInputCharacter('?');
    drawEntityText(idA, textA);
    CHECK(textA.find('?') != std::string::npos);
    drawEntityText(0x9999aaaabbbbccccull, textC);
    CHECK(textC == "Gamma");
}

int main()
{
    const fs::path dir = fs::temp_directory_path() / "p2e_ui_tests";
    fs::remove_all(dir);
    fs::create_directories(dir);
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    settings(dir);
    layouts(dir);
    themes();
    docking(dir);
    inspectorIdIsolation();
    jobs(dir);
    ImGui::DestroyContext();
    fs::remove_all(dir);
    std::printf(failures ? "%d failures\n" : "ui tests passed\n", failures);
    return failures ? 1 : 0;
}
