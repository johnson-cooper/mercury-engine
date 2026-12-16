// What the editor needs from the machine: finding PS2Build, offering to install it,
// and compiling C with the compiler it ships.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "compiler.hpp"
#include "process.hpp"

#include "p2e/game.h"

namespace fs = std::filesystem;
using namespace p2e;

static int failures = 0;
#define CHECK(condition)                                                    \
    do {                                                                    \
        if (!(condition)) {                                                 \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); \
            failures++;                                                     \
        }                                                                   \
    } while (0)

static std::string utf8(const fs::path& p)
{
    const auto u = p.u8string();
    return {u.begin(), u.end()};
}

static std::string read(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

static void write(const fs::path& p, const std::string& text) { std::ofstream(p, std::ios::binary) << text; }

// A made-up computer: these files and folders, these variables.
static Machine machine(Machine::Os os, std::set<std::string> files, std::set<std::string> folders,
                       std::vector<std::pair<std::string, std::string>> variables)
{
    Machine m;
    m.os = os;
    m.bundled = "/editor/tcc";
    m.file = [files](const fs::path& p) { return files.count(p.generic_string()) > 0; };
    m.directory = [folders](const fs::path& p) { return folders.count(p.generic_string()) > 0; };
    m.env = [variables](const char* name) {
        for (const auto& [key, value] : variables)
            if (key == name) return value;
        return std::string();
    };
    return m;
}

static InstallPlan plan(const Machine& m, Dependency which) { return installPlan(m, checkDependency(m, which)); }

static bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

static void setup()
{
    using Os = Machine::Os;
    const Machine bare = machine(Os::Windows, {"/editor/tcc/tcc.exe"}, {}, {{"LOCALAPPDATA", "/local"}});
    CHECK(!checkDependency(bare, Dependency::Ps2Build).found);
    CHECK(checkDependency(bare, Dependency::Compiler).found);
    const InstallPlan install = plan(bare, Dependency::Ps2Build);
    CHECK(!install.args.empty() && install.args.front() == "powershell.exe");
    CHECK(has(install.command, "https://ps2build.dev/install.ps1") && has(install.command, kPs2BuildVersion));

    // Installed since the editor started, so not yet on its PATH.
    const Machine fresh = machine(Os::Windows, {"/local/ps2build/ps2build.exe"}, {"/local/ps2build/toolchain/ee"},
                                  {{"LOCALAPPDATA", "/local"}, {"PATH", "/bin"}});
    CHECK(checkDependency(fresh, Dependency::Ps2Build).found);

    // Without its compiler, the fix is an update and not another install.
    const Machine half = machine(Os::Windows, {"/tools/ps2build.exe"}, {}, {{"PATH", "/nothing;/tools"}});
    CHECK(!checkDependency(half, Dependency::Ps2Build).found);
    CHECK(plan(half, Dependency::Ps2Build).args.size() == 2 && plan(half, Dependency::Ps2Build).args[1] == "update");

    const Machine gone = machine(Os::Windows, {}, {}, {});
    CHECK(!checkDependency(gone, Dependency::Compiler).found && plan(gone, Dependency::Compiler).args.empty());

    // Linux: the compiler is bundled, the C headers may not be there.
    const std::set<std::string> tools = {"/editor/tcc/tcc", "/usr/bin/apt-get", "/usr/bin/pkexec", "/usr/bin/curl"};
    const Machine noHeaders = machine(Os::Linux, tools, {}, {{"PATH", "/usr/bin"}, {"HOME", "/home/x"}});
    CHECK(!checkDependency(noHeaders, Dependency::Compiler).found);
    const InstallPlan headers = plan(noHeaders, Dependency::Compiler);
    CHECK(headers.args == std::vector<std::string>({"pkexec", "apt-get", "install", "-y", "libc6-dev"}));
    CHECK(headers.command == "sudo apt-get install -y libc6-dev");
    CHECK(plan(noHeaders, Dependency::Ps2Build).args.front() == "sh");

    // No way to ask for the password here: show the command instead.
    const Machine terminal = machine(Os::Linux, {"/editor/tcc/tcc", "/usr/bin/dnf"}, {}, {{"PATH", "/usr/bin"}});
    CHECK(plan(terminal, Dependency::Compiler).args.empty());
    CHECK(plan(terminal, Dependency::Compiler).command == "sudo dnf install -y glibc-devel");
    CHECK(plan(terminal, Dependency::Ps2Build).args.empty()); // needs curl first

    const Machine mac = machine(Os::Mac, {"/usr/bin/cc"}, {}, {});
    CHECK(!checkDependency(mac, Dependency::Compiler).found);
    CHECK(plan(mac, Dependency::Compiler).args == std::vector<std::string>({"xcode-select", "--install"}));
    const Machine tooled = machine(Os::Mac, {"/Library/Developer/CommandLineTools/usr/bin/clang"}, {}, {});
    CHECK(checkDependency(tooled, Dependency::Compiler).path.generic_string() == "/usr/bin/cc");
}

// Runs a program to the end, collecting what it says.
static bool run(const std::vector<std::string>& args, const fs::path& cwd, std::string& output)
{
    Process process;
    std::string error;
    output.clear();
    if (args.empty() || !process.start(args, cwd, true, error)) {
        output = error;
        return false;
    }
    int code = 1;
    for (const Uint64 end = SDL_GetTicks() + 60000; SDL_GetTicks() < end; SDL_Delay(5))
        if (process.poll(output, code)) return code == 0;
    process.kill();
    return false;
}

static void scripts(const Machine& m, const fs::path& source, const fs::path& dir, const std::string& sample, const std::string& file)
{
    const fs::path project = dir / sample;
    fs::create_directories(project / "scripts");
    fs::copy_file(source / "samples" / sample / "scripts" / file, project / "scripts" / file);
    const Compilation job = prepareScripts(m, project, source / "runtime" / "common", project / ".build" / "host");
    std::string said;
    const bool built = run(job.args, job.folder, said);
    if (!built) std::printf("%s\n", said.c_str());
    CHECK(built && fs::exists(job.output));
    if (!built) return;
    SDL_SharedObject* library = SDL_LoadObject(utf8(job.output).c_str());
    CHECK(library != nullptr);
    if (!library) return;
    const auto abi = reinterpret_cast<unsigned (*)()>(SDL_LoadFunction(library, "p2e_script_abi"));
    const auto table = reinterpret_cast<const P2eBehaviour*>(SDL_LoadFunction(library, "p2e_behaviours"));
    const auto count = reinterpret_cast<const std::uint32_t*>(SDL_LoadFunction(library, "p2e_behaviour_count"));
    // The same structures as this program's compiler lays out.
    CHECK(abi && abi() == sizeof(P2eWorld) * 31u + sizeof(P2eScript) * 7u + sizeof(P2eGame) + P2E_FORMAT_VERSION * 100000u);
    CHECK(table && count && *count > 0 && table[0].name && table[0].name[0]);
    SDL_UnloadObject(library);
}

// Compiles one of a sample extension's programs and runs it with `args`.
static bool extension(const Machine& m, const fs::path& source, const fs::path& dir, const std::string& folder,
                      const std::string& program, std::vector<std::string> args, std::string& said)
{
    const Compilation job = prepareCompile(m, dir / "extensions" / program, {{source / "samples" / "extensions" / folder, "source"}},
                                           {"source/" + program + ".c"}, {}, program, false);
    if (!run(job.args, job.folder, said)) return false;
    args.insert(args.begin(), utf8(job.output));
    return run(args, dir, said);
}

static void extensions(const Machine& m, const fs::path& source, const fs::path& dir)
{
    std::string said;
    const fs::path ppm = dir / "a b.ppm", tga = dir / "out.tga";
    write(ppm, std::string("P6\n# two pixels\n2 1\n255\n") + "\x01\x02\x03\x04\x05\x06");
    CHECK(extension(m, source, dir, "ppm-import", "ppm2tga", {utf8(ppm), utf8(tga)}, said));
    CHECK(has(said, "2x1 texture"));
    CHECK(read(tga).substr(18) == std::string("\x03\x02\x01\x06\x05\x04"));

    const fs::path scene = dir / "s.p2scene";
    write(scene, R"({"name":"Cave \"A\"","entities":[{"name":"a","components":{"mesh":{},"light":{"c":[1,2]}}},)"
                 R"({"name":"b","components":{"mesh":{"s":"}]"}}}]})");
    CHECK(extension(m, source, dir, "scene-report", "report", {"scene", utf8(scene)}, said));
    CHECK(has(said, "2 entities") && has(said, "2 mesh") && has(said, "1 light"));

    write(dir / "game.iso", "123456789");
    CHECK(extension(m, source, dir, "scene-report", "report", {"checksums", utf8(dir / "game.iso")}, said));
    CHECK(has(read(dir / "game.iso.crc32"), "cbf43926  game.iso")); // the CRC-32 check value
}

static void all()
{
    setup();

    const Machine m = Machine::current();
    const fs::path source = P2E_SOURCE_DIR;
    // Spaces and letters outside any one code page, as in a user's folder.
    const fs::path dir = fs::temp_directory_path() / u8"p2e compiler Zoë 漢";
    fs::remove_all(dir);
    fs::create_directories(dir);
    if (!checkDependency(m, Dependency::Compiler).found) {
        std::printf("no C compiler: %s\n", checkDependency(m, Dependency::Compiler).missing.c_str());
        failures++;
    } else {
        scripts(m, source, dir, "gameplay", "lantern.c");
        scripts(m, source, dir, "arena", "arena.c");
        scripts(m, source, dir, "rpg", "rpg.c");
        extensions(m, source, dir);
    }
    fs::remove_all(dir);
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0); // nothing lost if it dies
    try {
        all();
    } catch (const std::exception& error) {
        std::printf("FAIL: %s\n", error.what());
        failures++;
    }
    std::printf(failures ? "%d failures\n" : "compiler tests passed\n", failures);
    return failures ? 1 : 0;
}
