#include "layout.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>
#include <stdexcept>

#include <imgui.h>
#include <imgui_internal.h>

#include "cook.hpp"

namespace fs = std::filesystem;

namespace p2e {
namespace {

constexpr const char* kPanelNames[kPanelCount] = {"Hierarchy", "Viewport", "Inspector", "Assets", "Console", "PS2 Budget", "Scenes"};
constexpr const char* kPresetNames[kPresetCount] = {"Default", "Outliner right", "Large viewport", "Profiling"};
constexpr const char* kPresetKeys[kPresetCount] = {"default", "outliner", "viewport", "profiling"};

std::string mask(const bool (&show)[kPanelCount])
{
    std::string text;
    for (const bool on : show) text += on ? '1' : '0';
    return text;
}

void applyMask(const std::string& text, bool (&show)[kPanelCount])
{
    if (text.size() != kPanelCount) return;
    for (int i = 0; i < kPanelCount; i++) show[i] = text[static_cast<std::size_t>(i)] != '0';
}

fs::path layoutFile(const fs::path& prefDir, const std::string& name)
{
    if (prefDir.empty()) throw std::runtime_error("There is no settings folder to keep layouts in.");
    if (!validLayoutName(name)) throw std::runtime_error("Layout names are 1 to 40 letters, digits, spaces, - or _.");
    return prefDir / "layouts" / (name + ".layout");
}

} // namespace

const char* panelName(int panel) { return kPanelNames[panel]; }
const char* presetName(LayoutPreset preset) { return kPresetNames[static_cast<int>(preset)]; }
const char* presetKey(LayoutPreset preset) { return kPresetKeys[static_cast<int>(preset)]; }

bool presetFromKey(const char* key, LayoutPreset& preset)
{
    for (int i = 0; i < kPresetCount; i++)
        if (!std::strcmp(key, kPresetKeys[i])) {
            preset = static_cast<LayoutPreset>(i);
            return true;
        }
    return false;
}

UiSettings loadUiSettings(const fs::path& prefDir)
{
    UiSettings settings;
    if (prefDir.empty()) return settings;
    std::string text;
    try {
        text = readFile(prefDir / "ui.txt");
    } catch (const std::exception&) {
        return settings;
    }
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        const std::size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        const std::string key = line.substr(0, space), value = line.substr(space + 1);
        if (key == "theme") settings.theme = themeFromKey(value.c_str());
        else if (key == "panels") applyMask(value, settings.show);
        else if (key == "toolbar") settings.toolbar = value != "0";
        else if (key == "status") settings.statusBar = value != "0";
        else if (key == "layout") settings.layout = value.substr(0, 40);
    }
    return settings;
}

void saveUiSettings(const fs::path& prefDir, const UiSettings& settings)
{
    if (prefDir.empty()) return;
    writeFileAtomic(prefDir / "ui.txt", std::string("theme ") + themeKey(settings.theme) + "\npanels " + mask(settings.show) +
                                            "\ntoolbar " + (settings.toolbar ? "1" : "0") + "\nstatus " +
                                            (settings.statusBar ? "1" : "0") + "\nlayout " + settings.layout + "\n");
}

void buildLayout(unsigned dockspace, LayoutPreset preset, bool (&show)[kPanelCount])
{
    std::fill(std::begin(show), std::end(show), true);
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
    ImGuiID center = dockspace;
    const auto split = [&center](ImGuiDir side, float part) {
        return ImGui::DockBuilderSplitNode(center, side, part, nullptr, &center);
    };
    const auto dock = [](Panel panel, ImGuiID node) { ImGui::DockBuilderDockWindow(kPanelNames[panel], node); };

    if (preset == LayoutPreset::Default) {
        const ImGuiID bottom = split(ImGuiDir_Down, 0.32f);
        const ImGuiID left = split(ImGuiDir_Left, 0.18f);
        const ImGuiID right = split(ImGuiDir_Right, 0.30f);
        ImGuiID bottomRight = 0, bottomLeft = 0;
        ImGui::DockBuilderSplitNode(bottom, ImGuiDir_Right, 0.45f, &bottomRight, &bottomLeft);
        dock(kHierarchy, left);
        dock(kInspector, right);
        dock(kAssets, bottomLeft);
        dock(kScenes, bottomLeft);
        dock(kConsole, bottomLeft);
        dock(kBudget, bottomRight);
    } else if (preset == LayoutPreset::Outliner) {
        ImGuiID right = split(ImGuiDir_Right, 0.28f);
        const ImGuiID bottom = split(ImGuiDir_Down, 0.30f);
        ImGuiID top = 0;
        ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, 0.38f, &top, &right);
        dock(kHierarchy, top);
        dock(kInspector, right);
        dock(kBudget, right);
        dock(kAssets, bottom);
        dock(kScenes, bottom);
        dock(kConsole, bottom);
    } else if (preset == LayoutPreset::Viewport) {
        const ImGuiID bottom = split(ImGuiDir_Down, 0.22f);
        const ImGuiID left = split(ImGuiDir_Left, 0.15f);
        const ImGuiID right = split(ImGuiDir_Right, 0.24f);
        dock(kHierarchy, left);
        dock(kInspector, right);
        dock(kAssets, bottom);
        dock(kScenes, bottom);
        dock(kConsole, bottom);
        dock(kBudget, right);
        show[kBudget] = false;
    } else {
        const ImGuiID right = split(ImGuiDir_Right, 0.48f);
        const ImGuiID bottom = split(ImGuiDir_Down, 0.34f);
        const ImGuiID left = split(ImGuiDir_Left, 0.28f);
        dock(kBudget, right);
        dock(kHierarchy, left);
        dock(kInspector, left);
        dock(kConsole, bottom);
        dock(kAssets, bottom);
        dock(kScenes, bottom);
    }
    dock(kViewport, center);
    ImGui::DockBuilderFinish(dockspace);
}

bool validLayoutName(const std::string& name)
{
    if (name.empty() || name.size() > 40 || name.front() == ' ' || name.back() == ' ') return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isalnum(c) || c == ' ' || c == '-' || c == '_'; });
}

std::vector<std::string> savedLayouts(const fs::path& prefDir)
{
    std::vector<std::string> names;
    std::error_code ec;
    if (prefDir.empty()) return names;
    for (const auto& entry : fs::directory_iterator(prefDir / "layouts", ec)) {
        if (entry.path().extension() != ".layout") continue;
        const auto stem = entry.path().stem().u8string();
        std::string name(stem.begin(), stem.end());
        if (validLayoutName(name)) names.push_back(std::move(name));
    }
    std::sort(names.begin(), names.end());
    return names;
}

void saveLayout(const fs::path& prefDir, const std::string& name, const bool (&show)[kPanelCount])
{
    const fs::path file = layoutFile(prefDir, name);
    std::size_t size = 0;
    const char* ini = ImGui::SaveIniSettingsToMemory(&size);
    fs::create_directories(file.parent_path());
    writeFileAtomic(file, "panels " + mask(show) + "\n" + std::string(ini, size));
}

void loadLayout(const fs::path& prefDir, const std::string& name, bool (&show)[kPanelCount])
{
    const std::string text = readFile(layoutFile(prefDir, name));
    const std::size_t end = text.find('\n');
    if (text.compare(0, 7, "panels ") != 0 || end == std::string::npos) throw std::runtime_error("Not a layout file: " + name);
    applyMask(text.substr(7, end - 7), show);
    ImGui::LoadIniSettingsFromMemory(text.data() + end + 1, text.size() - end - 1);
}

void deleteLayout(const fs::path& prefDir, const std::string& name)
{
    fs::remove(layoutFile(prefDir, name));
}

} // namespace p2e
