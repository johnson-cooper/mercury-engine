// Compiles C that runs on this computer: project scripts, for Play, and C
// extensions. The bundled TinyCC on Windows and Linux, Apple's cc on macOS.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "setup.hpp"

namespace p2e {

// A folder whose .c and .h files are copied into the build folder as `as`.
struct SourceTree {
    std::filesystem::path folder;
    std::string as;
};

struct Compilation {
    std::vector<std::string> args; // run with `folder` as the working directory; empty without a compiler
    std::filesystem::path folder;
    std::filesystem::path output;
};

// Copies the trees into `build` and writes the command that compiles `sources`
// (names relative to `build`; empty means every .c copied, and those already in
// `build` itself) into a library or a program called `name`. Every file the
// compiler is given is relative to `build`, because TinyCC on Windows cannot open
// a path outside the system's code page. Removes the previous output. Throws if
// the files cannot be copied.
Compilation prepareCompile(const Machine& machine, const std::filesystem::path& build, const std::vector<SourceTree>& trees,
                           std::vector<std::string> sources, const std::vector<std::string>& options, const std::string& name,
                           bool library);

// The project's scripts together with the portable runtime in `common`, as the
// library Play loads.
Compilation prepareScripts(const Machine& machine, const std::filesystem::path& project, const std::filesystem::path& common,
                           const std::filesystem::path& build);

} // namespace p2e
