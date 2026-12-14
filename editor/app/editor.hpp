// Editor state shared by the panels.
#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "build.hpp"
#include "cook.hpp"
#include "document.hpp"
#include "renderer.hpp"

namespace p2e {

// The cooked scene running in the portable runtime, exactly as the PS2 would load it.
class Preview {
public:
    // Recooks from the document. Keeps the previous state and returns the error text on failure.
    std::string rebuild(const Document& doc, CookCache& cache);
    void reset() { valid_ = false; }
    const P2eWorld* world() const { return valid_ ? &world_ : nullptr; }
    P2eWorld* mutableWorld() { return valid_ ? &world_ : nullptr; }
    const P2ePak* pak() const { return valid_ ? &pak_ : nullptr; }
    const CookResult& cooked() const { return cooked_; }

private:
    struct alignas(16) Block { unsigned char bytes[16]; };
    CookResult cooked_;
    std::vector<Block> data_, arena_;
    P2ePak pak_{};
    P2eWorld world_{};
    bool valid_ = false;
};

struct OrbitCamera {
    float yaw = 0.6f, pitch = -0.45f, distance = 6.0f;
    float target[3] = {0, 0, 0};
    P2eMat4 world() const;
};

enum class DialogKind { NewProjectFolder, OpenProject, ImportAsset, Pcsx2 };

struct Editor {
    SDL_Window* window = nullptr;
    Document doc;
    bool open = false;
    Id selected = 0;

    GlRenderer renderer;
    Preview preview;
    CookCache cache;
    std::uint64_t cookedRevision = 0;
    OrbitCamera camera;
    bool gameView = false;
    bool nativeResolution = true;
    bool playing = false;
    float accumulator = 0;
    int gizmo = 0; // 0 move, 1 rotate, 2 scale

    std::vector<std::string> console;
    std::vector<std::filesystem::path> recent;
    std::filesystem::path prefDir;

    // File dialog results arrive on another thread.
    std::mutex dialogMutex;
    std::vector<std::pair<DialogKind, std::string>> dialogResults;

    bool quit = false;
    bool confirmQuit = false;
    bool askRecover = false;

    void log(const std::string& line);
    void openProject(const std::filesystem::path& file);
    void newProject(const std::filesystem::path& folder, const std::string& name);
    void save();
    void importAsset(const std::filesystem::path& file);
    void exportPak();
    void buildAndRun();
    BuildManager build;
    std::filesystem::path pcsx2Setting() const;
    void requestQuit();
    void loadRecent();

    void frame(float dt); // builds the whole UI
};

void drawViewport(Editor& editor, float dt);

} // namespace p2e
