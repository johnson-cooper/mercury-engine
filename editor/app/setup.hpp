// The programs the editor uses but does not contain: whether they are here, and
// the command that would install each one. Nothing here installs anything.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace p2e {

enum class Dependency { Ps2Build, Compiler };
inline constexpr Dependency kDependencies[] = {Dependency::Ps2Build, Dependency::Compiler};

// The PS2Build release the editor is tested with, and the one it installs.
inline constexpr char kPs2BuildVersion[] = "v2026.11.11";

// The computer being looked at, replaceable so the tests can describe another.
struct Machine {
    enum class Os { Windows, Linux, Mac };
    Os os = Os::Linux;
    std::function<std::string(const char*)> env; // empty when unset
    std::function<bool(const std::filesystem::path&)> file;
    std::function<bool(const std::filesystem::path&)> directory;
    std::filesystem::path bundled; // the editor's own compiler folder, "tcc"

    static Machine current();
};

// PS2Build: an override, PATH, then where its installer puts it, since a running
// editor does not see a PATH changed by an install. Compiler, for what runs on this
// computer: $MERCURY_CC, else the bundled TinyCC (Apple's cc on macOS). Empty if none.
std::filesystem::path findProgram(const Machine& machine, Dependency which);

struct DependencyStatus {
    Dependency id = Dependency::Ps2Build;
    bool found = false;
    std::filesystem::path path; // may be set although found is false: PS2Build without its toolchain
    std::string missing;        // what is wrong, when not found
};

DependencyStatus checkDependency(const Machine& machine, Dependency which);

struct InstallPlan {
    std::vector<std::string> args; // empty: the editor cannot run it, the user must
    std::string command;           // as shown and copied
    std::string note;
    std::string link;              // where to read about installing by hand
};

InstallPlan installPlan(const Machine& machine, const DependencyStatus& status);

const char* dependencyName(Dependency which);
const char* dependencyUse(Dependency which);

} // namespace p2e
