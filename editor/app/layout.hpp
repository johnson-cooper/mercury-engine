// Which panels are shown and how they are docked (built-in and saved window
// layouts), and the interface settings kept between runs.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "theme.hpp"

namespace p2e {

enum Panel { kHierarchy, kViewport, kInspector, kAssets, kConsole, kBudget, kScenes, kPanelCount };
const char* panelName(int panel); // also the window's title

enum class LayoutPreset { Default, Outliner, Viewport, Profiling };
constexpr int kPresetCount = 4;
const char* presetName(LayoutPreset preset);
const char* presetKey(LayoutPreset preset);                 // for --layout
bool presetFromKey(const char* key, LayoutPreset& preset); // false when unknown

struct UiSettings {
    Theme theme = Theme::Graphite;
    bool show[kPanelCount] = {true, true, true, true, true, true, true};
    bool toolbar = true, statusBar = true;
    std::string layout = "Default"; // the arrangement last chosen, for display
};

// A missing or damaged file gives the defaults.
UiSettings loadUiSettings(const std::filesystem::path& prefDir);
void saveUiSettings(const std::filesystem::path& prefDir, const UiSettings& settings);

// Rebuilds the dock tree and sets which panels show. Call before the dockspace
// is submitted in a frame.
void buildLayout(unsigned dockspace, LayoutPreset preset, bool (&show)[kPanelCount]);

// Saved layouts live in prefDir/layouts. Names are letters, digits, space, - and _.
bool validLayoutName(const std::string& name);
std::vector<std::string> savedLayouts(const std::filesystem::path& prefDir);
// Both throw on a file error. Call loadLayout between frames, not inside one.
void saveLayout(const std::filesystem::path& prefDir, const std::string& name, const bool (&show)[kPanelCount]);
void loadLayout(const std::filesystem::path& prefDir, const std::string& name, bool (&show)[kPanelCount]);
void deleteLayout(const std::filesystem::path& prefDir, const std::string& name);

} // namespace p2e
