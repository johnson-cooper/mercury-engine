#include "build.hpp"

#include <stdexcept>
#include <vector>

#include "package.hpp"
#include "setup.hpp"
#include "staging.hpp"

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
    // The client and lwIP's configuration only with the network feature. The
    // settings file sits beside the PAK, where the game looks for it: the
    // project's network.cfg, or a template to fill in, which is then kept.
    network_ = (project.features & kFeatureNetwork) != 0;
    networkFile_.clear();
    if (network_) {
        stageSources(runtime / "net" / "include", stage_ / "net" / "include");
        stageSources(runtime / "net" / "src", stage_ / "net" / "src");
        if (fs::is_regular_file(project.root / "network.cfg")) {
            networkFile_ = project.root / "network.cfg";
            stageFile(networkFile_, out_ / "NETWORK.CFG");
        } else if (!fs::exists(out_ / "NETWORK.CFG")) {
            writeFileAtomic(out_ / "NETWORK.CFG", networkTemplate());
        }
    } else {
        fs::remove_all(stage_ / "net");
    }
    // The build file leaves out what the project switched off. PS2Build's
    // earlier outputs are not reused across a change of flags or targets.
    const std::string yaml = stagedBuildFile(readFile(runtime / "ps2" / "staged.yaml"), project.features,
                                              (project.features & kFeatureNetwork) && networkRace(project));
    if (!fs::exists(stage_ / "ps2.yaml") || readFile(stage_ / "ps2.yaml") != yaml) {
        fs::remove_all(stage_ / "build");
        writeFileAtomic(stage_ / "ps2.yaml", yaml);
    }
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

    // By its full path: an install made since the editor started is not on its PATH.
    ps2buildTool_ = findProgram(Machine::current(), Dependency::Ps2Build);
    stripping_ = false;
    std::string error;
    if (!build_.start({ps2buildTool_.empty() ? std::string("ps2build") : utf8(ps2buildTool_), "build", "--toolchain", "gcc", "-o", "build/gcc"}, stage_, true, error))
        throw std::runtime_error("Cannot run PS2Build (is it on PATH?): " + error);
    log("Building with PS2Build in " + utf8(stage_));
}

void BuildManager::finishBuild(const Log& log)
{
    if (export_.destination.empty()) {
        succeeded_ = true;
        launch(log);
    } else {
        succeeded_ = package(log);
        if (succeeded_) exported_ = export_.destination;
    }
}

void BuildManager::poll(const Log& log)
{
    if (!build_.running()) return;
    int code = 0;
    const bool finished = build_.poll(pending_, code);
    for (std::size_t end; (end = pending_.find('\n')) != std::string::npos; pending_.erase(0, end + 1))
        log(pending_.substr(0, end > 0 && pending_[end - 1] == '\r' ? end - 1 : end));
    if (!finished) return;
    if (!pending_.empty()) log(pending_);
    pending_.clear();

    const fs::path unstripped = stage_ / "build" / "gcc" / "bin" / "game.elf";
    const fs::path stripped = stage_ / "build" / "gcc" / "bin" / "game.stripped.elf";

    if (stripping_) {
        stripping_ = false;
        std::error_code ec;
        if (code == 0 && fs::exists(stripped, ec)) {
            fs::copy_file(stripped, out_ / "game.elf", fs::copy_options::overwrite_existing, ec);
            if (!ec) {
                const auto rawSize = fs::file_size(unstripped, ec);
                const auto stripSize = fs::file_size(stripped, ec);
                const unsigned pct = rawSize > 0 && stripSize < rawSize
                                         ? static_cast<unsigned>((rawSize - stripSize) * 100u / rawSize)
                                         : 0u;
                log("Stripped game.elf: " + std::to_string(rawSize) + " -> " + std::to_string(stripSize) + " bytes (" +
                    std::to_string(pct) + "% smaller); unstripped kept as game.unstripped.elf.");
                finishBuild(log);
                return;
            }
        }
        log("warning: ELF strip failed (exit " + std::to_string(code) + "); falling back to unstripped game.elf.");
        fs::copy_file(unstripped, out_ / "game.elf", fs::copy_options::overwrite_existing, ec);
        if (ec) {
            log("Build FAILED: cannot copy the ELF: " + ec.message());
            return;
        }
        finishBuild(log);
        return;
    }

    if (code != 0 || !fs::exists(unstripped)) {
        log("Build FAILED (PS2Build exit code " + std::to_string(code) + ").");
        return;
    }
    std::error_code ec;
    fs::copy_file(unstripped, out_ / "game.unstripped.elf", fs::copy_options::overwrite_existing, ec);
    if (ec) {
        log("Build FAILED: cannot copy the unstripped ELF: " + ec.message());
        return;
    }
    const fs::path stripTool = findEeStrip(ps2buildTool_);
    if (!stripTool.empty()) {
        std::string error;
        if (build_.start({utf8(stripTool), "--strip-all", "-o", utf8(stripped), utf8(unstripped)}, stage_, true, error)) {
            stripping_ = true;
            return;
        }
        log("warning: cannot run " + utf8(stripTool) + " (" + error + "); using unstripped game.elf.");
    } else {
        log("warning: PS2Build EE strip tool not found; exporting unstripped game.elf.");
    }
    fs::copy_file(unstripped, out_ / "game.elf", fs::copy_options::overwrite_existing, ec);
    if (ec) {
        log("Build FAILED: cannot copy the ELF: " + ec.message());
        return;
    }
    log("Built " + utf8(out_ / "game.elf") + " and GAME.PAK.");
    finishBuild(log);
}

bool BuildManager::package(const Log& log)
{
    try {
        GamePackage game{out_ / "game.elf", out_ / "GAME.PAK", title_, findSdkNotices()};
        std::error_code ec;
        if (fs::is_regular_file(out_ / "game.unstripped.elf", ec)) game.unstrippedElf = out_ / "game.unstripped.elf";
        game.network = network_;
        game.networkFile = networkFile_;
        if (game.notices.empty())
            log("warning: PS2Build's license files were not found; add the PS2SDK notices yourself before sharing the game.");
        if (export_.iso) exportIso(game, export_.destination);
        else exportFolder(game, export_.destination);
        log("Exported " + utf8(export_.destination) +
            (game.unstrippedElf.empty() ? std::string() : " (includes both stripped and unstripped ELFs)"));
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
    emulator_.kill();
    std::string error;
    const bool started =
        emulator_.start({utf8(pcsx2_), "-batch", "-fastboot", "-elf", utf8(out_ / "game.elf")}, pcsx2_.parent_path(), false, error);
    if (started) ++launches_;
    log(started ? "Launched PCSX2. The game loads GAME.PAK over host:, which needs HostFs enabled."
                : "Cannot launch PCSX2: " + error);
}

void BuildManager::cancel(const Log& log)
{
    if (!build_.running()) return;
    build_.kill();
    stripping_ = false;
    log("Build cancelled.");
}

void BuildManager::shutdown()
{
    cancel([](const std::string&) {});
    emulator_.release(); // the game keeps running
}

} // namespace p2e
