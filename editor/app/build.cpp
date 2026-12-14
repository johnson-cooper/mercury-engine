#include "build.hpp"

#include <stdexcept>
#include <vector>

#include "package.hpp"

namespace fs = std::filesystem;

namespace p2e {
namespace {

std::string utf8(const fs::path& p)
{
    const auto u = p.u8string();
    return {u.begin(), u.end()};
}

// Rewrites a staged file only when it differs, so PS2Build stays incremental.
void stageFile(const fs::path& from, const fs::path& to)
{
    const std::string bytes = readFile(from);
    if (fs::exists(to) && readFile(to) == bytes) return;
    fs::create_directories(to.parent_path());
    writeFileAtomic(to, bytes);
}

void stageSources(const fs::path& from, const fs::path& to)
{
    if (!fs::is_directory(from)) throw std::runtime_error("Missing runtime sources: " + utf8(from));
    fs::remove_all(to); // drop sources that no longer exist upstream
    for (auto it = fs::recursive_directory_iterator(from); it != fs::recursive_directory_iterator(); ++it) {
        const auto& entry = *it;
        if (entry.is_directory() && entry.path().filename() == "build") it.disable_recursion_pending(); // local outputs
        if (!entry.is_regular_file()) continue;
        const fs::path ext = entry.path().extension();
        if (ext == ".c" || ext == ".h" || ext == ".vsm" || ext == ".vcl" || ext == ".i" || ext == ".inc")
            stageFile(entry.path(), to / fs::relative(entry.path(), from));
    }
}

SDL_Process* spawn(const std::vector<std::string>& args, const fs::path& cwd, bool capture)
{
    std::vector<const char*> argv;
    for (const auto& a : args) argv.push_back(a.c_str());
    argv.push_back(nullptr);
    const SDL_PropertiesID props = SDL_CreateProperties();
    const std::string dir = utf8(cwd);
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, dir.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, capture ? SDL_PROCESS_STDIO_APP : SDL_PROCESS_STDIO_NULL);
    if (capture) SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    return process;
}

} // namespace

fs::path BuildManager::engineRoot()
{
    if (const char* env = SDL_getenv("P2E_ENGINE_ROOT")) return fs::path(env);
    if (const char* base = SDL_GetBasePath()) {
        const fs::path beside(reinterpret_cast<const char8_t*>(base));
        std::error_code ec;
        if (fs::is_directory(beside / "runtime" / "ps2", ec)) return beside;
    }
    return fs::path(P2E_SOURCE_DIR);
}

fs::path BuildManager::findPcsx2(const fs::path& saved)
{
    if (const char* env = SDL_getenv("P2E_PCSX2")) return fs::path(env);
    if (!saved.empty() && fs::exists(saved)) return saved;
    const fs::path instance = engineRoot() / ".emu" / "pcsx2" / "pcsx2-qt.exe";
    return fs::exists(instance) ? instance : fs::path();
}

void BuildManager::start(const Project& project, const Scene& scene, const std::string& scenePath, const fs::path& pcsx2, const Log& log,
                         const Export& to)
{
    if (busy()) return;
    export_ = to;
    title_ = project.name;
    succeeded_ = false;
    pending_.clear();
    pcsx2_ = pcsx2;

    const CookResult cooked = cook(project, scene, nullptr, scenePath);
    for (const auto& w : cooked.warnings) log("warning: " + w);
    for (const auto& b : cooked.blockers) log("error: " + b);
    if (!cooked.blockers.empty()) throw std::runtime_error("The scene exceeds PS2 limits; nothing was built.");

    const fs::path runtime = engineRoot() / "runtime";
    stage_ = project.root / ".build" / "ps2";
    out_ = project.root / ".build" / "export";
    fs::create_directories(out_);
    writeFileAtomic(out_ / "GAME.PAK", std::string(cooked.pak.begin(), cooked.pak.end()));
    stageSources(runtime / "common" / "include", stage_ / "common" / "include");
    stageSources(runtime / "common" / "src", stage_ / "common" / "src");
    stageSources(runtime / "ps2", stage_ / "ps2");
    stageFile(runtime / "ps2" / "staged.yaml", stage_ / "ps2.yaml");
    bool scripted = false;
    if (fs::is_directory(project.root / "scripts"))
        for (const auto& entry : fs::recursive_directory_iterator(project.root / "scripts"))
            scripted = scripted || (entry.is_regular_file() && entry.path().extension() == ".c");
    if (scripted) {
        stageSources(project.root / "scripts", stage_ / "scripts");
    } else {
        fs::remove_all(stage_ / "scripts");
        stageFile(runtime / "scripts" / "default.c", stage_ / "scripts" / "default.c");
    }

    const char* tool = SDL_getenv("P2E_PS2BUILD");
    build_ = spawn({tool ? tool : "ps2build", "build", "--toolchain", "gcc", "-o", "build/gcc"}, stage_, true);
    if (!build_) throw std::runtime_error(std::string("Cannot run PS2Build (is it on PATH?): ") + SDL_GetError());
    log("Building with PS2Build in " + utf8(stage_));
}

void BuildManager::poll(const Log& log)
{
    if (!build_) return;
    int code = 0;
    // Check for exit first, so output written before exiting is still drained below.
    const bool finished = SDL_WaitProcess(build_, false, &code);
    SDL_IOStream* output = SDL_GetProcessOutput(build_);
    char buffer[4096];
    for (std::size_t n; output && (n = SDL_ReadIO(output, buffer, sizeof buffer)) > 0;) pending_.append(buffer, n);
    for (std::size_t end; (end = pending_.find('\n')) != std::string::npos; pending_.erase(0, end + 1))
        log(pending_.substr(0, end > 0 && pending_[end - 1] == '\r' ? end - 1 : end));
    if (!finished) return;
    if (!pending_.empty()) log(pending_);
    pending_.clear();
    SDL_DestroyProcess(build_);
    build_ = nullptr;

    const fs::path elf = stage_ / "build" / "gcc" / "bin" / "game.elf";
    if (code != 0 || !fs::exists(elf)) {
        log("Build FAILED (PS2Build exit code " + std::to_string(code) + ").");
        return;
    }
    std::error_code ec;
    fs::copy_file(elf, out_ / "game.elf", fs::copy_options::overwrite_existing, ec);
    if (ec) {
        log("Build FAILED: cannot copy the ELF: " + ec.message());
        return;
    }
    log("Built " + utf8(out_ / "game.elf") + " and GAME.PAK.");
    if (export_.destination.empty()) {
        succeeded_ = true;
        launch(log);
    } else {
        succeeded_ = package(log);
    }
}

bool BuildManager::package(const Log& log)
{
    try {
        const GamePackage game{out_ / "game.elf", out_ / "GAME.PAK", title_, findSdkNotices()};
        if (game.notices.empty())
            log("warning: PS2Build's license files were not found; add the PS2SDK notices yourself before sharing the game.");
        if (export_.iso) exportIso(game, export_.destination);
        else exportFolder(game, export_.destination);
        log("Exported " + utf8(export_.destination));
        return true;
    } catch (const std::exception& error) {
        log(std::string("Export FAILED: ") + error.what());
        return false;
    }
}

fs::path BuildManager::emulatorLog() const
{
    // A portable install keeps its data beside the executable.
    const fs::path beside = pcsx2_.parent_path();
    if (fs::exists(beside / "portable.ini") || fs::exists(beside / "portable.txt")) return beside / "logs" / "emulog.txt";
    const char* documents = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    return documents ? fs::path(reinterpret_cast<const char8_t*>(documents)) / "PCSX2" / "logs" / "emulog.txt" : fs::path();
}

void BuildManager::launch(const Log& log)
{
    if (pcsx2_.empty()) {
        log("PCSX2 not set. Choose it with Build > Set PCSX2 executable.");
        return;
    }
    if (emulator_) {
        SDL_KillProcess(emulator_, true);
        SDL_WaitProcess(emulator_, true, nullptr);
        SDL_DestroyProcess(emulator_);
    }
    emulator_ = spawn({utf8(pcsx2_), "-batch", "-fastboot", "-elf", utf8(out_ / "game.elf")}, pcsx2_.parent_path(), false);
    if (emulator_) ++launches_;
    log(emulator_ ? "Launched PCSX2. The game loads GAME.PAK over host:, which needs HostFs enabled."
                  : std::string("Cannot launch PCSX2: ") + SDL_GetError());
}

void BuildManager::cancel(const Log& log)
{
    if (!build_) return;
    SDL_KillProcess(build_, true);
    SDL_DestroyProcess(build_);
    build_ = nullptr;
    log("Build cancelled.");
}

void BuildManager::shutdown()
{
    cancel([](const std::string&) {});
    if (emulator_) SDL_DestroyProcess(emulator_); // releases the handle, process keeps running
    emulator_ = nullptr;
}

} // namespace p2e
