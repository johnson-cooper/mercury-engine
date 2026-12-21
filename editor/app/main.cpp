// mercury-engine [project.p2proj] [--screenshot out.png [--game] [--play] [--select name]
//            [--tab warnings|memory|gs|audio|scenes|profiler|targets] [--report file]
//            [--frames N]  capture after N frames (of play, with --play)]
//            [--scene scenes/name.p2scene] [--show about|shortcuts|extensions|setup|game-data|replication]
// mercury-engine project.p2proj --build      build and run once, then exit
//   with --screenshot: stay until the game has reported for a while, then capture
// mercury-engine project.p2proj --play-clients N [--screenshot out.png]
// mercury-engine project.p2proj --export folder-or-file.iso   build, write the game, exit
// [--theme graphite|midnight|light|contrast] [--layout default|outliner|viewport|profiling]
// [--import file]    add an asset after opening
// MERCURY_SETTINGS=folder keeps settings, logs and approved extensions there.
// UI checks without touching the real mouse, combined with --screenshot:
//   [--tool paint|erase|rect] [--brush N] [--drag x0,y0,x1,y1]... [--undo N] [--save]
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_internal.h>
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

// The window's icon, from the image beside the program.
static void setIcon(SDL_Window* window)
{
    const char* base = SDL_GetBasePath();
    if (!base) return;
    if (SDL_Surface* icon = SDL_LoadPNG((std::string(base) + "mercury-engine.png").c_str())) {
        SDL_SetWindowIcon(window, icon);
        SDL_DestroySurface(icon);
    }
}

// Feeds scripted left-button drags to the UI, one after another from frame 8.
// Returns the frame at which the last one has been released.
static int dragEvents(const std::vector<std::array<float, 4>>& drags, int frame)
{
    constexpr int first = 8, length = 14, held = 10;
    const int at = frame - first;
    if (at >= 0 && at / length < static_cast<int>(drags.size())) {
        const auto& d = drags[static_cast<std::size_t>(at / length)];
        const int step = at % length;
        const float t = step < 2 ? 0.0f : step > held ? 1.0f : static_cast<float>(step - 2) / (held - 2);
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(d[0] + (d[2] - d[0]) * t, d[1] + (d[3] - d[1]) * t);
        if (step == 1) io.AddMouseButtonEvent(0, true);
        if (step == held + 1) io.AddMouseButtonEvent(0, false);
    }
    return first + length * static_cast<int>(drags.size());
}

int main(int argc, char** argv)
{
    const char* projectArg = nullptr;
    const char* screenshot = nullptr;
    const char* select = nullptr;
    const char* tab = nullptr;
    const char* reportArg = nullptr;
    const char* sceneArg = nullptr;
    const char* show = nullptr;
    const char* importArg = nullptr;
    bool game = false, play = false, buildOnce = false, saveAfter = false;
    const char* tool = nullptr;
    const char* themeArg = nullptr;
    const char* layoutArg = nullptr;
    const char* exportArg = nullptr;
    int brush = 0, undo = 0, capture = 0, networkClients = 0;
    std::vector<std::array<float, 4>> drags;
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) screenshot = argv[++i];
        else if (!std::strcmp(argv[i], "--select") && i + 1 < argc) select = argv[++i];
        else if (!std::strcmp(argv[i], "--tab") && i + 1 < argc) tab = argv[++i];
        else if (!std::strcmp(argv[i], "--report") && i + 1 < argc) reportArg = argv[++i];
        else if (!std::strcmp(argv[i], "--game")) game = true;
        else if (!std::strcmp(argv[i], "--play")) play = true;
        else if (!std::strcmp(argv[i], "--play-clients")) {
            if (++i >= argc) return 2;
            const char* end = argv[i] + std::strlen(argv[i]);
            const auto count = std::from_chars(argv[i], end, networkClients);
            if (count.ec != std::errc{} || count.ptr != end || networkClients < 2 ||
                networkClients > p2e::NetPlaytest::maxClients) return 2;
        }
        else if (!std::strcmp(argv[i], "--build")) buildOnce = true;
        else if (!std::strcmp(argv[i], "--export") && i + 1 < argc) exportArg = argv[++i];
        else if (!std::strcmp(argv[i], "--theme") && i + 1 < argc) themeArg = argv[++i];
        else if (!std::strcmp(argv[i], "--layout") && i + 1 < argc) layoutArg = argv[++i];
        else if (!std::strcmp(argv[i], "--save")) saveAfter = true;
        else if (!std::strcmp(argv[i], "--tool") && i + 1 < argc) tool = argv[++i];
        else if (!std::strcmp(argv[i], "--brush") && i + 1 < argc) brush = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--undo") && i + 1 < argc) undo = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) capture = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--scene") && i + 1 < argc) sceneArg = argv[++i];
        else if (!std::strcmp(argv[i], "--show") && i + 1 < argc) show = argv[++i];
        else if (!std::strcmp(argv[i], "--import") && i + 1 < argc) importArg = argv[++i];
        else if (!std::strcmp(argv[i], "--drag") && i + 1 < argc) {
            std::array<float, 4> d{};
            if (std::sscanf(argv[++i], "%f,%f,%f,%f", &d[0], &d[1], &d[2], &d[3]) == 4) drags.push_back(d);
        }
        else projectArg = argv[i];
    }

    SDL_SetAppMetadata("Mercury Engine", MERCURY_VERSION, "io.github.johnson-cooper.mercury-engine");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        return 1;
    }
    // Play mode works without them, so failure is not fatal.
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) SDL_Log("no audio: %s", SDL_GetError());
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) SDL_Log("no gamepad support: %s", SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    const float display = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    const float dpi = display > 0 ? display : 1.0f;
    SDL_Window* window = SDL_CreateWindow("Mercury Engine", static_cast<int>(1280 * dpi), static_cast<int>(800 * dpi),
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : nullptr;
    if (!context) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Mercury Engine", "OpenGL 3.3 is required.", window);
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    setIcon(window);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    // A drag that starts on a view or an empty part of a panel must not move the panel.
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    p2e::loadEditorFont();
    ImGui_ImplSDL3_InitForOpenGL(window, context);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    static p2e::Editor editor;
    editor.window = window;
    static std::string iniPath;
    if (exportArg) buildOnce = true;
    const auto path = [](const char* text) { return fs::path(std::u8string(reinterpret_cast<const char8_t*>(text))); };
    if (const char* folder = SDL_getenv("MERCURY_SETTINGS"); folder && *folder) {
        std::error_code ec;
        fs::create_directories(path(folder), ec);
        editor.prefDir = path(folder);
    } else if (screenshot || buildOnce || networkClients) {
        // Automation leaves the user's settings alone.
    } else if (char* pref = SDL_GetPrefPath("MercuryEngine", "editor")) {
        editor.prefDir = path(pref);
        SDL_free(pref);
    }
    if (screenshot || buildOnce || networkClients) {
        io.IniFilename = nullptr; // reproducible layout
    } else if (!editor.prefDir.empty()) {
        const auto ini = (editor.prefDir / "layout.ini").u8string();
        iniPath.assign(ini.begin(), ini.end());
        io.IniFilename = iniPath.c_str();
        editor.startLog();
        editor.loadRecent();
        editor.ui = p2e::loadUiSettings(editor.prefDir);
    }
    editor.scale = dpi;
    if (themeArg) editor.ui.theme = p2e::themeFromKey(themeArg);
    if (p2e::LayoutPreset preset{}; layoutArg && p2e::presetFromKey(layoutArg, preset)) editor.applyPreset = preset;
    p2e::applyTheme(editor.ui.theme, dpi);
    if (!editor.renderer.init()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Mercury Engine", "Could not initialise the renderer.", window);
        return 1;
    }
    p2e::loadLogo(editor);
    if (!screenshot && !buildOnce && !networkClients) p2e::offerSetup(editor);
    if (projectArg) editor.openProject(projectArg);
    if (sceneArg && editor.open) editor.openScene(sceneArg);
    editor.gameView = game;
    if (importArg) editor.importAsset(path(importArg));
    if (reportArg) editor.openReport(fs::path(std::u8string(reinterpret_cast<const char8_t*>(reportArg))));
    if (tab) editor.budgetTab = tab;
    if (select) {
        std::string names(select);
        for (std::size_t at = 0; at < names.size();) {
            std::size_t comma = names.find(',', at);
            if (comma == std::string::npos) comma = names.size();
            const std::string wanted = names.substr(at, comma - at);
            for (const auto& e : editor.doc.scene.entities)
                if (e.name == wanted) editor.addSelect(e.id);
            at = comma + 1;
        }
    }
    if (screenshot || buildOnce || networkClients) editor.askRecover = false;
    editor.showAbout = show && !std::strcmp(show, "about");
    editor.showGameData = show && !std::strcmp(show, "game-data");
    editor.showReplication = show && !std::strcmp(show, "replication");
    editor.showShortcuts = show && !std::strcmp(show, "shortcuts");
    editor.showExtensions = show && !std::strcmp(show, "extensions");
    editor.askFeatures = show && !std::strcmp(show, "features");
    if (show && !std::strcmp(show, "scenes")) {
        editor.ui.show[p2e::kScenes] = true;
        editor.focusScenes = true;
    }
    if (show && !std::strcmp(show, "setup")) p2e::openSetup(editor);
    if (tool)
        editor.tool = !std::strcmp(tool, "paint") ? p2e::Tool::Paint
                      : !std::strcmp(tool, "erase") ? p2e::Tool::Erase
                      : !std::strcmp(tool, "rect")  ? p2e::Tool::Rect
                                                    : p2e::Tool::Select;
    if (brush > 0) editor.brush = static_cast<std::uint16_t>(brush);
    if (networkClients && (play || buildOnce || !editor.startNetworkPlaytest(networkClients))) {
        SDL_Log("Could not start the network playtest.");
        return 1;
    }
    if (buildOnce) {
        if (!editor.open) return 1;
        const auto report = [](const std::string& line) { editor.log(line); };
        try {
            p2e::BuildManager::Export to;
            if (exportArg) {
                to.destination = fs::path(std::u8string(reinterpret_cast<const char8_t*>(exportArg)));
                to.iso = to.destination.extension() == ".iso";
            }
            editor.build.start(editor.doc.project, editor.doc.scene, editor.doc.scenePath,
                               p2e::BuildManager::findPcsx2(editor.pcsx2Setting()), report, to);
        } catch (const std::exception& error) {
            editor.log(error.what());
            return 1;
        }
    }

    Uint64 last = SDL_GetTicksNS();
    const Uint64 networkDeadline = last + 25'000'000'000ull;
    float sinceAutosave = 0;
    int frames = 0, exitCode = 0, gesturesDone = 0;
    Uint64 launched = 0;
    bool playAsked = false;
    while (!editor.quit) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) editor.requestQuit();
            if (event.type == SDL_EVENT_DROP_FILE && event.drop.data)
                editor.importAsset(fs::path(std::u8string(reinterpret_cast<const char8_t*>(event.drop.data))));
        }
        const Uint64 now = SDL_GetTicksNS();
        // A capture steps one game tick a frame, so that "after N frames" shows the
        // same moment whether or not the display paces the loop.
        const float dt = screenshot ? 1.0f / 60.0f : static_cast<float>(now - last) * 1e-9f;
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

        editor.beforeFrame();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        if (screenshot) gesturesDone = dragEvents(drags, frames);
        ImGui::NewFrame();
        ImGuizmo::BeginFrame();
        // An error in one frame must not take unsaved work with it.
        ImGuiErrorRecoveryState state;
        ImGui::ErrorRecoveryStoreState(&state);
        try {
            editor.frame(dt);
        } catch (const std::exception& error) {
            ImGui::ErrorRecoveryTryToRecoverState(&state);
            editor.log(std::string("Internal error: ") + error.what());
            if (editor.open) {
                try {
                    editor.doc.autosave();
                } catch (const std::exception& failed) {
                    editor.log(failed.what());
                }
            }
        }
        if (play && frames == 1 && !playAsked) {
            playAsked = true;
            editor.setPlaying(true);
        }
        ImGui::Render();

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        glViewport(0, 0, w, h);
        const ImVec4 clear = ImGui::GetStyleColorVec4(ImGuiCol_DockingEmptyBg);
        glClearColor(clear.x, clear.y, clear.z, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        if (buildOnce && !editor.build.busy() && !editor.jobs.busy()) {
            if (!screenshot || !editor.build.succeeded()) {
                exitCode = editor.build.succeeded() ? 0 : 1;
                editor.quit = true;
            } else if (!launched) {
                launched = now;
            }
        }
        if (!editor.playPending) ++frames; // compiling scripts does not count
        if (screenshot && !drags.empty() && frames == gesturesDone + 1) {
            editor.doc.commit();
            for (int i = 0; i < undo; i++) editor.doc.undo();
            if (saveAfter) editor.save();
        }
        if (networkClients) {
            const std::string players = " seated " + std::to_string(networkClients) + " state playing ";
            const bool ready = editor.networkPlaytest.stats().find(players) != std::string::npos;
            if (ready || !editor.networkPlaytest.running() || now >= networkDeadline) {
                exitCode = ready && (!screenshot || saveScreenshot(window, screenshot)) ? 0 : 1;
                if (exitCode) SDL_Log("%s\n%s", editor.networkPlaytest.status().c_str(), editor.networkPlaytest.log().c_str());
                editor.quit = true;
            }
        }
        const int captureAt = capture > 0 ? capture : std::max(play ? 60 : 12, drags.empty() ? 0 : gesturesDone + 4);
        if (screenshot && !networkClients && (buildOnce ? launched && now - launched > 15'000'000'000ull : frames == captureAt)) {
            // Without a project this captures the welcome window.
                const bool ready = !projectArg || (editor.open && editor.preview.world() && (!play || editor.playing));
                const bool measured = !buildOnce || !editor.capture.perf.empty();
                exitCode = ready && saveScreenshot(window, screenshot) && measured ? 0 : 1;
                // For tools that cut the picture out: its rectangle in the screenshot.
                const ImVec2 pixels = io.DisplayFramebufferScale;
                std::printf("viewport %d %d %d %d\n", static_cast<int>(editor.viewRect[0] * pixels.x),
                            static_cast<int>(editor.viewRect[1] * pixels.y), static_cast<int>(editor.viewRect[2] * pixels.x),
                            static_cast<int>(editor.viewRect[3] * pixels.y));
            editor.quit = true;
        }
        SDL_GL_SwapWindow(window);
    }

    editor.stopNetworkPlaytest();
    editor.jobs.shutdown();
    editor.installs.shutdown();
    editor.endLog();
    editor.build.shutdown();
    editor.scripts.shutdown();
    editor.play.shutdown();
    editor.renderer.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return exitCode;
}
