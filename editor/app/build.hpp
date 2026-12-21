// Export and test: cook, stage the PS2 runtime, run PS2Build, launch PCSX2.
// Non-blocking: call poll() once per frame.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <utility>

#include <SDL3/SDL.h>

#include "cook.hpp"
#include "process.hpp"

namespace p2e {

// Where to write a finished game. Without a destination the build is run in PCSX2.
struct ExportTarget {
    std::filesystem::path destination; // a folder, or the ISO file
    bool iso = false;
};

class BuildManager {
public:
    using Log = std::function<void(const std::string&)>;

    using Export = ExportTarget;

    // Throws if the scene does not cook or files cannot be staged.
    void start(const Project& project, const Scene& scene, const std::string& scenePath, const std::filesystem::path& pcsx2, const Log& log,
               const Export& to = {});
    void poll(const Log& log);
    void cancel(const Log& log);
    void shutdown(); // stops a running build; leaves the emulator alone

    bool busy() const { return build_.running(); }
    bool succeeded() const { return succeeded_; }
    // Where a game was just exported to, once; empty otherwise.
    std::filesystem::path takeExported() { return std::exchange(exported_, {}); }
    // How often this object has started the emulator, and the log that run writes.
    unsigned launches() const { return launches_; }
    std::filesystem::path emulatorLog() const;

    // Folder holding runtime/: $P2E_ENGINE_ROOT, else the program's own folder (a
    // packaged editor), else the source tree this was built from.
    static std::filesystem::path engineRoot();
    // $P2E_PCSX2, else the saved setting, else this checkout's private instance. Empty if none.
    static std::filesystem::path findPcsx2(const std::filesystem::path& saved);

private:
    void launch(const Log& log);
    bool package(const Log& log);
    void finishBuild(const Log& log);

    Process build_;
    Process emulator_; // only ever a process this object started
    std::filesystem::path stage_, out_, pcsx2_, ps2buildTool_;
    std::filesystem::path networkFile_; // the project's network.cfg, if it has one
    bool network_ = false;              // of the build under way
    bool stripping_ = false;            // post-build ee-strip pass
    std::string pending_, title_;
    Export export_;
    std::filesystem::path exported_;
    bool succeeded_ = false;
    unsigned launches_ = 0;
};

} // namespace p2e
