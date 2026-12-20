// The Help menu, the About and shortcut windows, and the logo.
#include <imgui.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include "editor.hpp"

namespace p2e {
namespace {

constexpr char kSite[] = "https://johnson-cooper.github.io/mercury-engine/";
constexpr char kRepository[] = "https://github.com/johnson-cooper/mercury-engine";

void visit(Editor& e, const std::string& url)
{
    if (!SDL_OpenURL(url.c_str())) e.log("Cannot open " + url + ": " + SDL_GetError());
}

struct Shortcut {
    const char* keys;
    const char* does;
};
constexpr Shortcut kShortcuts[] = {
    {"Ctrl+S", "Save the scene"},
    {"F5", "Build and Run in PCSX2"},
    {"Esc", "Stop Play"},
    {"Ctrl+Z / Ctrl+Y", "Undo / redo"},
    {"Ctrl+D / Del", "Duplicate / delete the selection"},
    {"W / E / R", "3D: move, rotate, scale"},
    {"V / B / E / R", "2D: select, paint, erase, fill"},
    {"Hold Ctrl (drag)", "Viewport: temporarily toggle grid snap"},
    {"Right drag / wheel", "Viewport: turn or pan / zoom"},
};

} // namespace

void loadLogo(Editor& e)
{
    const char* base = SDL_GetBasePath();
    if (!base) return;
    SDL_Surface* file = SDL_LoadPNG((std::string(base) + "mercury-engine.png").c_str());
    if (!file) return;
    SDL_Surface* rgba = SDL_ConvertSurface(file, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(file);
    if (!rgba) return;
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, rgba->pitch / 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rgba->w, rgba->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba->pixels);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    SDL_DestroySurface(rgba);
    e.logo = texture;
}

void drawLogo(const Editor& e, float size)
{
    if (e.logo) ImGui::Image(static_cast<ImTextureID>(e.logo), ImVec2(size, size));
}

void helpMenu(Editor& e)
{
    if (ImGui::MenuItem("Getting started")) visit(e, std::string(kSite) + "getting-started.html");
    if (ImGui::MenuItem("Documentation")) visit(e, kSite);
    if (ImGui::MenuItem("Keyboard shortcuts")) e.showShortcuts = true;
    if (ImGui::MenuItem("Set up tools...")) openSetup(e);
    ImGui::Separator();
    if (ImGui::MenuItem("Report a problem")) visit(e, std::string(kRepository) + "/issues");
    if (ImGui::MenuItem("Open the log folder", nullptr, false, !e.prefDir.empty())) {
        const auto folder = e.prefDir.generic_u8string();
        visit(e, "file:///" + std::string(folder.begin() + (folder.starts_with(u8"/") ? 1 : 0), folder.end()));
    }
    ImGui::Separator();
    if (ImGui::MenuItem("About Mercury Engine")) e.showAbout = true;
}

void helpWindows(Editor& e)
{
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    if (e.showAbout) {
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::Begin("About Mercury Engine", &e.showAbout,
                         ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
            drawLogo(e, ImGui::GetFontSize() * 8);
            ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::TextUnformatted("Mercury Engine " MERCURY_VERSION);
            ImGui::TextDisabled("Build %s", MERCURY_COMMIT);
            ImGui::Spacing();
            ImGui::TextUnformatted("An editor and native runtime for PlayStation 2 homebrew.");
            ImGui::TextDisabled("Not affiliated with or endorsed by Sony.");
            ImGui::Spacing();
            if (ImGui::Button("Website")) visit(e, kSite);
            ImGui::SameLine();
            if (ImGui::Button("Source")) visit(e, kRepository);
            ImGui::EndGroup();
        }
        ImGui::End();
    }
    if (e.showShortcuts) {
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::Begin("Keyboard shortcuts", &e.showShortcuts,
                         ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
            if (ImGui::BeginTable("keys", 2, ImGuiTableFlags_RowBg)) {
                for (const Shortcut& s : kShortcuts) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(s.keys);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(s.does);
                }
                ImGui::EndTable();
            }
        }
        ImGui::End();
    }
}

} // namespace p2e
