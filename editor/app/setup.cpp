#include "setup.hpp"

#include <SDL3/SDL.h>

namespace fs = std::filesystem;

namespace p2e {
namespace {

constexpr char kPs2BuildGuide[] = "https://ps2build.dev/guide/installation";

std::string utf8(const fs::path& p)
{
    const auto u = p.u8string();
    return {u.begin(), u.end()};
}

fs::path path(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())); }

// Every place PATH offers `name`, in order.
std::vector<fs::path> onPath(const Machine& m, const std::string& name)
{
    const bool windows = m.os == Machine::Os::Windows;
    const std::string list = m.env("PATH");
    std::vector<fs::path> out;
    for (std::size_t at = 0; at < list.size();) {
        std::size_t end = list.find(windows ? ';' : ':', at);
        if (end == std::string::npos) end = list.size();
        if (end > at) {
            const fs::path file = path(list.substr(at, end - at)) / (windows ? name + ".exe" : name);
            if (m.file(file)) out.push_back(file);
        }
        at = end + 1;
    }
    return out;
}

fs::path first(const Machine& m, const std::string& name)
{
    const auto all = onPath(m, name);
    return all.empty() ? fs::path() : all.front();
}

fs::path firstFile(const Machine& m, const std::vector<fs::path>& candidates)
{
    for (const auto& c : candidates)
        if (m.file(c)) return c;
    return {};
}

fs::path ps2build(const Machine& m)
{
    if (const std::string tool = m.env("P2E_PS2BUILD"); !tool.empty()) return path(tool);
    if (const fs::path found = first(m, "ps2build"); !found.empty()) return found;
    const bool windows = m.os == Machine::Os::Windows;
    const char* name = windows ? "ps2build.exe" : "ps2build";
    if (const std::string dir = m.env("PS2BUILD_INSTALL_DIR"); !dir.empty()) return firstFile(m, {path(dir) / name});
    const std::string home = m.env(windows ? "LOCALAPPDATA" : "HOME");
    if (home.empty()) return {};
    return firstFile(m, {windows ? path(home) / "ps2build" / name : path(home) / ".local" / "share" / "ps2build" / name});
}

fs::path compiler(const Machine& m)
{
    if (const std::string tool = m.env("MERCURY_CC"); !tool.empty()) return path(tool);
    if (m.os != Machine::Os::Mac)
        return firstFile(m, {m.bundled / (m.os == Machine::Os::Windows ? "tcc.exe" : "tcc")});
    // /usr/bin/cc exists on every Mac, as a stub until the tools are installed.
    const bool tools = m.file("/Library/Developer/CommandLineTools/usr/bin/clang") ||
                       m.directory("/Applications/Xcode.app/Contents/Developer");
    return tools ? fs::path("/usr/bin/cc") : fs::path();
}

// The distribution's package manager, and its package of C library headers.
struct Packages {
    const char* manager;
    std::vector<std::string> install;
    const char* headers;
};

InstallPlan linuxHeaders(const Machine& m)
{
    const Packages known[] = {
        {"apt-get", {"install", "-y"}, "libc6-dev"},
        {"dnf", {"install", "-y"}, "glibc-devel"},
        {"pacman", {"-S", "--needed", "--noconfirm"}, "glibc"},
        {"zypper", {"--non-interactive", "install"}, "glibc-devel"},
    };
    InstallPlan plan;
    for (const Packages& p : known) {
        if (first(m, p.manager).empty()) continue;
        std::vector<std::string> args = {p.manager};
        args.insert(args.end(), p.install.begin(), p.install.end());
        args.push_back(p.headers);
        plan.command = "sudo";
        for (const auto& a : args) plan.command += " " + a;
        if (!first(m, "pkexec").empty()) {
            plan.args = {"pkexec"};
            plan.args.insert(plan.args.end(), args.begin(), args.end());
            plan.note = "Your system asks for your password; the editor never sees it.";
        } else {
            plan.note = "Run this in a terminal, then check again.";
        }
        return plan;
    }
    plan.note = "Install the C library's development headers with your package manager, then check again.";
    return plan;
}

InstallPlan ps2buildPlan(const Machine& m, const DependencyStatus& status)
{
    InstallPlan plan;
    plan.link = kPs2BuildGuide;
    if (!status.path.empty()) { // there, but without its compiler and SDK
        plan.args = {utf8(status.path), "update"};
        plan.command = "ps2build update";
        plan.note = "Downloads the PS2 compiler and PS2SDK.";
        return plan;
    }
    const std::string version = kPs2BuildVersion;
    if (m.os == Machine::Os::Windows) {
        plan.command = "$env:PS2BUILD_INSTALL_VERSION='" + version + "'; irm https://ps2build.dev/install.ps1 | iex";
        plan.args = {"powershell.exe", "-NoProfile", "-NonInteractive", "-Command", plan.command};
        plan.note = "Runs PS2Build's own installer from ps2build.dev. It installs PS2Build, the PS2 compiler and PS2SDK "
                    "for your user only, and adds PS2Build to your PATH.";
        return plan;
    }
    // Fetched first, so a failed download is a failed install and not an empty script.
    const std::string script = "s=$(curl -sSfL https://ps2build.dev/install.sh) || exit 1; printf '%s\\n' \"$s\" | "
                               "PS2BUILD_INSTALL_VERSION=" + version + " sh";
    plan.command = script;
    if (first(m, "curl").empty()) {
        plan.note = "curl is needed first; install it with your package manager, then check again.";
        return plan;
    }
    plan.args = {"sh", "-c", script};
    plan.note = "Runs PS2Build's own installer from ps2build.dev. It installs PS2Build, the PS2 compiler and PS2SDK "
                "for your user only, and adds PS2Build to your shell's PATH.";
    return plan;
}

} // namespace

Machine Machine::current()
{
    Machine m;
#if defined(_WIN32)
    m.os = Os::Windows;
#elif defined(__APPLE__)
    m.os = Os::Mac;
#endif
    m.env = [](const char* name) {
        const char* value = SDL_getenv(name);
        return std::string(value ? value : "");
    };
    m.file = [](const fs::path& p) {
        std::error_code ec;
        if (fs::is_regular_file(p, ec)) return true;
        // winget and Store programs are links that cannot be followed.
        const fs::file_status link = fs::symlink_status(p, ec);
        return ec == std::error_code() && fs::exists(link) && !fs::is_directory(link) && !fs::is_symlink(link);
    };
    m.directory = [](const fs::path& p) {
        std::error_code ec;
        return fs::is_directory(p, ec);
    };
#ifdef MERCURY_TCC_DIR
    m.bundled = MERCURY_TCC_DIR; // the tests
#else
    if (const char* base = SDL_GetBasePath()) m.bundled = path(base) / "tcc";
#endif
    return m;
}

fs::path findProgram(const Machine& machine, Dependency which)
{
    return which == Dependency::Ps2Build ? ps2build(machine) : compiler(machine);
}

DependencyStatus checkDependency(const Machine& machine, Dependency which)
{
    DependencyStatus status{which, false, findProgram(machine, which), "not installed"};
    if (status.path.empty()) return status;
    status.found = true;
    status.missing.clear();
    if (which == Dependency::Ps2Build && !machine.directory(status.path.parent_path() / "toolchain" / "ee") &&
        machine.env("P2E_PS2BUILD").empty()) {
        status.found = false;
        status.missing = "installed, but without the PS2 compiler";
    }
    if (which == Dependency::Compiler && machine.os == Machine::Os::Linux &&
        !(machine.file("/usr/include/stdio.h") && machine.file("/usr/include/math.h"))) {
        status.found = false;
        status.missing = "the C library headers are not installed";
    }
    return status;
}

InstallPlan installPlan(const Machine& m, const DependencyStatus& status)
{
    if (status.id == Dependency::Ps2Build) return ps2buildPlan(m, status);
    InstallPlan plan;
    if (m.os == Machine::Os::Mac) {
        plan.args = {"xcode-select", "--install"};
        plan.command = "xcode-select --install";
        plan.note = "Opens Apple's installer for the Command Line Tools. Check again when it has finished.";
        plan.link = "https://developer.apple.com/xcode/resources/";
    } else if (m.os == Machine::Os::Linux && !status.path.empty()) {
        plan = linuxHeaders(m);
    } else {
        plan.note = "The editor's \"tcc\" folder is missing. Unpack Mercury Engine again.";
        plan.link = "https://github.com/johnson-cooper/mercury-engine/releases";
    }
    return plan;
}

const char* dependencyName(Dependency which)
{
    return which == Dependency::Ps2Build ? "PS2Build" : "C compiler";
}

const char* dependencyUse(Dependency which)
{
    return which == Dependency::Ps2Build ? "Builds your game for the PS2: Build and Run, and Export."
                                         : "Compiles your project's scripts for Play in the editor, and C extensions.";
}

} // namespace p2e
