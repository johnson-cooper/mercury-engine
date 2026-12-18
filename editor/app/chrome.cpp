// The frame around the panels: the View menu, the toolbar and the status bar.
#include <algorithm>
#include <cstdio>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include "editor.hpp"

namespace p2e {
namespace {

// Green for starting the game, red for stopping it, whatever the theme.
bool coloured(const char* label, ImU32 colour)
{
    ImGui::PushStyleColor(ImGuiCol_Button, colour);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(colour));
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32_WHITE);
    const bool pressed = ImGui::Button(label);
    ImGui::PopStyleColor(3);
    return pressed;
}

void divider()
{
    ImGui::SameLine();
    ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
    ImGui::SameLine();
}

float buttonWidth(const char* label) { return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2; }

void layoutItems(Editor& e)
{
    for (int i = 0; i < kPresetCount; i++) {
        const auto preset = static_cast<LayoutPreset>(i);
        if (ImGui::MenuItem(presetName(preset), nullptr, e.ui.layout == presetName(preset))) e.applyPreset = preset;
    }
    const auto saved = savedLayouts(e.prefDir);
    if (!saved.empty()) ImGui::Separator();
    for (const auto& name : saved) {
        ImGui::PushID(name.c_str());
        if (ImGui::MenuItem(name.c_str(), nullptr, e.ui.layout == name)) e.applyLayoutName = name;
        ImGui::PopID();
    }
}

} // namespace

void viewMenu(Editor& e, bool& askLayoutName)
{
    if (ImGui::BeginMenu("Theme")) {
        for (int i = 0; i < kThemeCount; i++) {
            const auto theme = static_cast<Theme>(i);
            if (ImGui::MenuItem(themeName(theme), nullptr, e.ui.theme == theme)) e.setTheme(theme);
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Layout")) {
        layoutItems(e);
        ImGui::Separator();
        if (ImGui::MenuItem("Save layout as...", nullptr, false, !e.prefDir.empty())) askLayoutName = true;
        if (ImGui::BeginMenu("Delete layout", !savedLayouts(e.prefDir).empty())) {
            for (const auto& name : savedLayouts(e.prefDir))
                if (ImGui::MenuItem(name.c_str())) e.removeLayout(name);
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    ImGui::Separator();
    bool changed = false;
    for (int i = 0; i < kPanelCount; i++) changed |= ImGui::MenuItem(panelName(i), nullptr, &e.ui.show[i]);
    ImGui::Separator();
    changed |= ImGui::MenuItem("Toolbar", nullptr, &e.ui.toolbar);
    changed |= ImGui::MenuItem("Status bar", nullptr, &e.ui.statusBar);
    if (changed) e.saveUi();
}

void layoutNamePopup(Editor& e, bool open)
{
    static std::string name;
    if (open) {
        name = "My layout";
        ImGui::OpenPopup("Save layout");
    }
    if (ImGui::BeginPopupModal("Save layout", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::InputText("Name", &name);
        ImGui::TextDisabled("Letters, digits, spaces, - and _. An existing name is replaced.");
        ImGui::BeginDisabled(!validLayoutName(name));
        if (ImGui::Button("Save")) {
            e.storeLayout(name);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void mainToolbar(Editor& e)
{
    if (!e.ui.toolbar) return;
    const ImGuiStyle& style = ImGui::GetStyle();
    const float height = ImGui::GetFrameHeight() + style.WindowPadding.y * 2;
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
    const bool shown = ImGui::BeginViewportSideBar("##toolbar", ImGui::GetMainViewport(), ImGuiDir_Up, height,
                                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor();
    if (shown) {
        ImGui::BeginDisabled(!e.doc.dirty());
        if (ImGui::Button("Save")) e.save();
        ImGui::EndDisabled();
        divider();
        ImGui::BeginDisabled(e.playing || !e.doc.canUndo());
        if (ImGui::Button("Undo")) e.doc.undo();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(e.playing || !e.doc.canRedo());
        if (ImGui::Button("Redo")) e.doc.redo();
        ImGui::EndDisabled();

        // The run controls sit in the middle of the window.
        const float width = buttonWidth("   Play   ") + buttonWidth("Build and Run") + buttonWidth("Export...") + style.ItemSpacing.x * 2;
        ImGui::SameLine(std::max((ImGui::GetWindowWidth() - width) * 0.5f, ImGui::GetCursorPosX() + width * 0.1f));
        if (e.playing ? coloured("   Stop   ", IM_COL32(176, 58, 58, 255)) : coloured("   Play   ", IM_COL32(46, 133, 64, 255)))
            e.setPlaying(!e.playing);
        ImGui::SetItemTooltip(e.playing ? "Stop (Esc)" : "Run the scene here, on the desktop runtime");
        ImGui::SameLine();
        ImGui::BeginDisabled(e.build.busy());
        if (ImGui::Button("Build and Run")) e.buildAndRun();
        ImGui::SetItemTooltip("Build for PS2 and start it in PCSX2 (F5)");
        ImGui::SameLine();
        if (ImGui::Button("Export...")) ImGui::OpenPopup("export");
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("export")) {
            if (ImGui::MenuItem("Game folder (USB, memory card, MMCE)...")) e.exportDialog(false);
            if (ImGui::MenuItem("ISO image...")) e.exportDialog(true);
            if (ImGui::MenuItem("Dedicated server folder...")) e.exportServerDialog();
            ImGui::EndPopup();
        }

        const std::string label = "Layout: " + e.ui.layout;
        const float right = ImGui::GetWindowWidth() - buttonWidth(label.c_str()) - style.WindowPadding.x;
        ImGui::SameLine();
        if (right > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(right);
        if (ImGui::Button(label.c_str())) ImGui::OpenPopup("layouts");
        if (ImGui::BeginPopup("layouts")) {
            layoutItems(e);
            ImGui::EndPopup();
        }
    }
    ImGui::End();
}

void statusBar(Editor& e)
{
    if (!e.ui.statusBar) return;
    if (ImGui::BeginViewportSideBar("##status", ImGui::GetMainViewport(), ImGuiDir_Down, ImGui::GetFrameHeight(),
                                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar)) {
        if (ImGui::BeginMenuBar()) {
            char budget[160] = "Budget unavailable";
            bool over = true;
            if (e.budget) {
                const BudgetReport& r = *e.budget;
                over = !r.fits();
                std::snprintf(budget, sizeof budget, "%sGS textures %zu / %u KiB   SPU2 %zu / %u KiB   PAK %zu KiB",
                              over ? "OVER BUDGET   " : "", (r.textureBytes + r.clutBytes + r.sectorTextureBytes + 1023) / 1024,
                              static_cast<unsigned>(P2E_GS_TEXTURE_BYTES / 1024), (r.soundBytes + 1023) / 1024,
                              static_cast<unsigned>(P2E_SPU_SAMPLE_BYTES / 1024), (r.pakBytes + 1023) / 1024);
            }
            const float right = ImGui::GetWindowWidth() - ImGui::CalcTextSize(budget).x - ImGui::GetStyle().WindowPadding.x * 2;

            ImGui::TextUnformatted(e.build.busy() ? "Building..." : e.playing ? "Playing" : "Ready");
            divider();
            ImGui::Text("%s%s", e.doc.scenePath.c_str(), e.doc.dirty() ? " (unsaved)" : "");
            divider();
            // The latest console line, cut off where the budget figures start. It is
            // drawn directly, so that its full length does not push them off the bar.
            const float from = ImGui::GetCursorPosX(), spacing = ImGui::GetStyle().ItemSpacing.x;
            if (!e.console.empty() && right - spacing > from) {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                const ImVec2 end(at.x + right - spacing - from, at.y + ImGui::GetFrameHeight());
                const std::string& line = e.console.back();
                ImDrawList* draw = ImGui::GetWindowDrawList();
                draw->PushClipRect(at, end, true);
                draw->AddText(ImVec2(at.x, at.y + ImGui::GetStyle().FramePadding.y), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                              line.c_str(), line.c_str() + std::min(line.find('\n'), line.size()));
                draw->PopClipRect();
            }
            ImGui::SetCursorPosX(std::max(right, from));
            if (over) ImGui::TextColored(ImVec4(0.95f, 0.36f, 0.32f, 1.0f), "%s", budget);
            else ImGui::TextUnformatted(budget);
            ImGui::EndMenuBar();
        }
    }
    ImGui::End();
}

} // namespace p2e
