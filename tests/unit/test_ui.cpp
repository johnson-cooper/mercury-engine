// The editor's themes, window layouts and interface settings, without a window.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include <imgui.h>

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

    bool show[kPanelCount] = {true, true, true, true, true, true};
    show[kConsole] = false;
    saveLayout(dir, "Mine", show);
    saveLayout(dir, "Another", show);
    const auto names = savedLayouts(dir);
    CHECK(names.size() == 2 && names[0] == "Another" && names[1] == "Mine");

    bool loaded[kPanelCount] = {true, true, true, true, true, true};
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
    ImGui::DestroyContext();
    fs::remove_all(dir);
    std::printf(failures ? "%d failures\n" : "ui tests passed\n", failures);
    return failures ? 1 : 0;
}
