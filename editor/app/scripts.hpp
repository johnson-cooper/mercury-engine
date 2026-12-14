// The project's gameplay scripts on the desktop: compiled by the editor's C
// compiler into a library that the preview binds, and where Play mode saves.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

#include <SDL3/SDL.h>

#include "p2e/game.h"
#include "p2e/save.h"
#include "process.hpp"
#include "project.hpp"

namespace p2e {

class ScriptLibrary {
public:
    using Log = std::function<void(const std::string&)>;

    // True when the loaded table matches the project's sources (empty for a
    // project without scripts). Otherwise starts a build if one can be started
    // and returns false; poll() until building() is false, then ask again.
    bool ready(const Project& project, const Log& log);
    void poll(const Log& log);
    bool building() const { return process_.running(); }
    // The sources as they are now did not build.
    bool failed() const { return !failed_.empty() && failed_ == wanted_; }

    const P2eBehaviour* behaviours() const { return behaviours_; }
    std::uint32_t count() const { return count_; }
    bool has(const std::string& name) const;

    void retry() { failed_.clear(); } // build again even though the sources are the same
    void unload(); // nothing may still be bound to the table
    void shutdown();

private:
    void finish(const Log& log);

    Process process_;
    SDL_SharedObject* object_ = nullptr;
    const P2eBehaviour* behaviours_ = nullptr;
    std::uint32_t count_ = 0;
    std::filesystem::path built_; // the library the compiler is writing
    std::string loaded_, wanted_, failed_, output_;
};

// Save files in a folder, for Play mode. Valid while the object lives.
class FileStorage {
public:
    explicit FileStorage(std::filesystem::path folder);
    const P2eStorage* storage() const { return &table_; }

private:
    std::filesystem::path folder_;
    P2eStorage table_;
};

const char* saveStatusName(std::uint32_t status);

} // namespace p2e
