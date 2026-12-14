// p2e_editor [project.p2proj] [--screenshot out.png [--game] [--select name]]
// p2e_editor project.p2proj --build      build and run once, then exit
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <ImGuizmo.h>
#include <stb_image_write.h>

#include "editor.hpp"

namespace fs = std::filesystem;

static bool saveScreenshot(SDL_Window* window, const char* file)
{
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    std::vector<unsigned char> pixels(static_cast<size_t>(w) * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    stbi_flip_vertically_on_write(1);
    return stbi_write_png(file, w, h, 3, pixels.data(), w * 3) != 0;
}

int main(int argc, char** argv)
{
    const char* projectArg = nullptr;
    const char* screenshot = nullptr;
    const char* select = nullptr;
    bool game = false, buildOnce = false;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) screenshot = argv[++i];
        else if (!std::strcmp(argv[i], "--select") && i + 1 < argc) select = argv[++i];
        else if (!std::strcmp(argv[i], "--game")) game = true;
        else if (!std::strcmp(argv[i], "--build")) buildOnce = true;
        else projectArg = argv[i];
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    const float display = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    const float dpi = display > 0 ? display : 1.0f;
    SDL_Window* window = SDL_CreateWindow("PS2 Engine Editor", static_cast<int>(1280 * dpi), static_cast<int>(800 * dpi),
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : nullptr;
    if (!context) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Editor", "OpenGL 3.3 is required.", window);
        return 1;
    }
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().ScaleAllSizes(dpi);
    ImGui::GetStyle().FontScaleDpi = dpi;
    ImGui_ImplSDL3_InitForOpenGL(window, context);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    static p2e::Editor editor;
    editor.window = window;
    static std::string iniPath;
    if (screenshot || buildOnce) {
        io.IniFilename = nullptr; // reproducible layout
    } else if (char* pref = SDL_GetPrefPath("p2e", "editor")) {
        editor.prefDir = fs::path(std::u8string(reinterpret_cast<const char8_t*>(pref)));
        SDL_free(pref);
        const auto ini = (editor.prefDir / "layout.ini").u8string();
        iniPath.assign(ini.begin(), ini.end());
        io.IniFilename = iniPath.c_str();
        editor.loadRecent();
    }
    if (!editor.renderer.init()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Editor", "Could not initialise the renderer.", window);
        return 1;
    }
    if (projectArg) editor.openProject(projectArg);
    editor.gameView = game;
    if (select)
        for (const auto& e : editor.doc.scene.entities)
            if (e.name == select) editor.selected = e.id;
    if (screenshot || buildOnce) editor.askRecover = false;
    if (buildOnce) {
        if (!editor.open) return 1;
        const auto report = [](const std::string& line) { editor.log(line); };
        try {
            editor.build.start(editor.doc.project, editor.doc.scene, p2e::BuildManager::findPcsx2(editor.pcsx2Setting()), report);
        } catch (const std::exception& error) {
            editor.log(error.what());
            return 1;
        }
    }

    Uint64 last = SDL_GetTicksNS();
    float sinceAutosave = 0;
    int frames = 0, exitCode = 0;
    while (!editor.quit) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) editor.requestQuit();
            if (event.type == SDL_EVENT_DROP_FILE && event.drop.data)
                editor.importAsset(fs::path(std::u8string(reinterpret_cast<const char8_t*>(event.drop.data))));
        }
        const Uint64 now = SDL_GetTicksNS();
        const float dt = static_cast<float>(now - last) * 1e-9f;
        last = now;
        sinceAutosave += dt;
        if (sinceAutosave > 30.0f && editor.open && !editor.askRecover && !screenshot) {
            sinceAutosave = 0;
            try {
                editor.doc.commit();
                editor.doc.autosave();
            } catch (const std::exception& error) {
                editor.log(error.what());
            }
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        ImGuizmo::BeginFrame();
        editor.frame(dt);
        ImGui::Render();

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.08f, 0.08f, 0.09f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (buildOnce && !editor.build.busy()) {
            exitCode = editor.build.succeeded() ? 0 : 1;
            editor.quit = true;
        }
        if (screenshot && ++frames == 12) {
            exitCode = editor.open && editor.preview.world() && saveScreenshot(window, screenshot) ? 0 : 1;
            editor.quit = true;
        }
        SDL_GL_SwapWindow(window);
    }

    editor.build.shutdown();
    editor.renderer.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return exitCode;
}
