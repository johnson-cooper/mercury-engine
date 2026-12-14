#include "theme.hpp"

#include <cstring>
#include <string>

#include <SDL3/SDL.h>
#include <imgui.h>

namespace p2e {
namespace {

constexpr ImVec4 rgb(unsigned value, float alpha = 1.0f)
{
    return ImVec4(static_cast<float>(value >> 16 & 255) / 255.0f, static_cast<float>(value >> 8 & 255) / 255.0f,
                  static_cast<float>(value & 255) / 255.0f, alpha);
}

struct Palette {
    const char* key;
    const char* name;
    bool light;
    unsigned frame;   // menu, title and tool bars, and the gaps between panels
    unsigned panel;   // panel background
    unsigned input;   // text fields, sliders
    unsigned control; // buttons, headers
    unsigned hover;
    unsigned accent;
    unsigned accentHover;
    unsigned border;
    unsigned text;
    unsigned dim;
};

constexpr Palette kPalettes[kThemeCount] = {
    {"graphite", "Graphite (dark)", false, 0x151515, 0x242424, 0x161616, 0x383838, 0x4a4a4a, 0x0f6ecd, 0x2b88e6, 0x3a3a3a,
     0xdcdcdc, 0x858585},
    {"midnight", "Midnight (blue)", false, 0x0d1017, 0x161b26, 0x0e121a, 0x252d3d, 0x333e54, 0x5b6ee1, 0x7486f0, 0x2b3446,
     0xd5dbe8, 0x717b91},
    {"light", "Light", true, 0xd4d6da, 0xecedef, 0xffffff, 0xd9dbe0, 0xc8ccd4, 0x2a70c8, 0x4088dc, 0xb4b8c0, 0x1c1e22, 0x6e727a},
    {"contrast", "High contrast", false, 0x000000, 0x000000, 0x0a0a0a, 0x262626, 0x404040, 0x8a6d00, 0xb08c00, 0xbfbfbf,
     0xffffff, 0xb4b4b4},
};

} // namespace

const char* themeName(Theme theme) { return kPalettes[static_cast<int>(theme)].name; }
const char* themeKey(Theme theme) { return kPalettes[static_cast<int>(theme)].key; }

Theme themeFromKey(const char* key)
{
    for (int i = 0; i < kThemeCount; i++)
        if (key && !std::strcmp(key, kPalettes[i].key)) return static_cast<Theme>(i);
    return Theme::Graphite;
}

void applyTheme(Theme theme, float scale)
{
    const Palette& p = kPalettes[static_cast<int>(theme)];
    ImGuiStyle style; // start over, so switching twice does not scale twice
    if (p.light) ImGui::StyleColorsLight(&style);
    else ImGui::StyleColorsDark(&style);

    style.FontSizeBase = 15.0f;
    style.WindowPadding = ImVec2(8, 8);
    style.FramePadding = ImVec2(8, 4);
    style.CellPadding = ImVec2(6, 3);
    style.ItemSpacing = ImVec2(8, 5);
    style.ItemInnerSpacing = ImVec2(6, 4);
    style.IndentSpacing = 18;
    style.ScrollbarSize = 13;
    style.GrabMinSize = 11;
    style.WindowBorderSize = 1;
    style.ChildBorderSize = 1;
    style.PopupBorderSize = 1;
    style.FrameBorderSize = 1;
    style.TabBorderSize = 0;
    style.TabBarOverlineSize = 2;
    style.WindowRounding = 0;
    style.ChildRounding = 3;
    style.FrameRounding = 3;
    style.PopupRounding = 4;
    style.ScrollbarRounding = 6;
    style.GrabRounding = 3;
    style.TabRounding = 4;
    style.DockingSeparatorSize = 2;
    style.WindowMenuButtonPosition = ImGuiDir_None;
    style.DockingNodeHasCloseButton = false; // each tab has its own

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = rgb(p.text);
    c[ImGuiCol_TextDisabled] = rgb(p.dim);
    c[ImGuiCol_WindowBg] = rgb(p.panel);
    c[ImGuiCol_ChildBg] = rgb(p.panel, 0);
    c[ImGuiCol_PopupBg] = rgb(p.panel, 0.98f);
    c[ImGuiCol_Border] = rgb(p.border);
    c[ImGuiCol_BorderShadow] = rgb(0, 0);
    c[ImGuiCol_FrameBg] = rgb(p.input);
    c[ImGuiCol_FrameBgHovered] = rgb(p.control, 0.7f);
    c[ImGuiCol_FrameBgActive] = rgb(p.control);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = c[ImGuiCol_TitleBgCollapsed] = rgb(p.frame);
    c[ImGuiCol_MenuBarBg] = rgb(p.frame);
    c[ImGuiCol_ScrollbarBg] = rgb(p.panel, 0);
    c[ImGuiCol_ScrollbarGrab] = rgb(p.control);
    c[ImGuiCol_ScrollbarGrabHovered] = rgb(p.hover);
    c[ImGuiCol_ScrollbarGrabActive] = rgb(p.accent);
    c[ImGuiCol_CheckMark] = rgb(theme == Theme::Contrast ? 0xffd400 : p.accentHover);
    c[ImGuiCol_SliderGrab] = rgb(p.accent);
    c[ImGuiCol_SliderGrabActive] = rgb(p.accentHover);
    c[ImGuiCol_Button] = rgb(p.control);
    c[ImGuiCol_ButtonHovered] = rgb(p.hover);
    c[ImGuiCol_ButtonActive] = rgb(p.accent);
    c[ImGuiCol_Header] = rgb(p.accent, p.light ? 0.30f : 0.55f);
    c[ImGuiCol_HeaderHovered] = rgb(p.hover);
    c[ImGuiCol_HeaderActive] = rgb(p.accent, p.light ? 0.45f : 0.85f);
    c[ImGuiCol_Separator] = rgb(p.border);
    c[ImGuiCol_SeparatorHovered] = rgb(p.accent);
    c[ImGuiCol_SeparatorActive] = rgb(p.accentHover);
    c[ImGuiCol_ResizeGrip] = rgb(p.control, 0.5f);
    c[ImGuiCol_ResizeGripHovered] = rgb(p.accent);
    c[ImGuiCol_ResizeGripActive] = rgb(p.accentHover);
    c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = rgb(p.frame);
    c[ImGuiCol_TabHovered] = rgb(p.hover);
    c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] = rgb(p.panel);
    c[ImGuiCol_TabSelectedOverline] = rgb(p.accentHover);
    c[ImGuiCol_TabDimmedSelectedOverline] = rgb(p.border);
    c[ImGuiCol_DockingPreview] = rgb(p.accentHover, 0.6f);
    c[ImGuiCol_DockingEmptyBg] = rgb(p.frame);
    c[ImGuiCol_PlotHistogram] = rgb(p.accent);
    c[ImGuiCol_PlotHistogramHovered] = rgb(p.accentHover);
    c[ImGuiCol_TableHeaderBg] = rgb(p.frame);
    c[ImGuiCol_TableBorderStrong] = rgb(p.border);
    c[ImGuiCol_TableBorderLight] = rgb(p.border, 0.6f);
    c[ImGuiCol_TableRowBg] = rgb(p.panel, 0);
    c[ImGuiCol_TableRowBgAlt] = rgb(p.light ? 0x000000 : 0xffffff, 0.03f);
    c[ImGuiCol_TextSelectedBg] = rgb(p.accent, 0.45f);
    c[ImGuiCol_NavCursor] = rgb(p.accentHover);

    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;
    ImGui::GetStyle() = style;
}

void loadEditorFont()
{
    const char* base = SDL_GetBasePath();
    if (!base) return;
    const std::string file = std::string(base) + "fonts/Roboto-Medium.ttf";
    if (SDL_GetPathInfo(file.c_str(), nullptr)) ImGui::GetIO().Fonts->AddFontFromFileTTF(file.c_str());
}

} // namespace p2e
