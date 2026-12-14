#include "scripts.hpp"

#include "compiler.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "build.hpp"

namespace fs = std::filesystem;

namespace p2e {
namespace {

std::string utf8(const fs::path& p)
{
    const auto u = p.generic_u8string();
    return {u.begin(), u.end()};
}

std::vector<fs::path> sources(const fs::path& folder, bool headers)
{
    std::vector<fs::path> out;
    if (!fs::is_directory(folder)) return out;
    for (const auto& entry : fs::recursive_directory_iterator(folder)) {
        const fs::path ext = entry.path().extension();
        if (entry.is_regular_file() && (ext == ".c" || (headers && ext == ".h"))) out.push_back(entry.path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

// Changes whenever a script, the runtime or the compiler's input list changes.
std::string signature(const fs::path& project, const fs::path& common)
{
    std::uint64_t h = 14695981039346656037ull;
    const auto mix = [&](const std::string& bytes) {
        for (const char c : bytes) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        h = (h ^ 0xFF) * 1099511628211ull;
    };
    for (const auto& folder : {project / "scripts", common / "src", common / "include"}) {
        for (const auto& file : sources(folder, true)) {
            mix(utf8(file));
            mix(readFile(file));
        }
    }
    return idToString(h);
}

unsigned expectedAbi()
{
    return static_cast<unsigned>(sizeof(P2eWorld) * 31u + sizeof(P2eScript) * 7u + sizeof(P2eGame) + P2E_FORMAT_VERSION * 100000u);
}

} // namespace

bool ScriptLibrary::has(const std::string& name) const
{
    for (std::uint32_t i = 0; i < count_; i++)
        if (behaviours_[i].name && name == behaviours_[i].name) return true;
    return false;
}

bool ScriptLibrary::ready(const Project& project, const Log& log)
{
    if (process_.running()) return false;
    if (sources(project.root / "scripts", false).empty()) {
        unload();
        return true;
    }
    const fs::path common = BuildManager::engineRoot() / "runtime" / "common";
    wanted_ = signature(project.root, common);
    if (wanted_ == loaded_) return true;
    if (wanted_ == failed_) return false;
    const fs::path host = project.root / ".build" / "host";
    Compilation job;
    try {
        job = prepareScripts(Machine::current(), project.root, common, host);
    } catch (const std::exception& error) {
        failed_ = wanted_;
        log(std::string("Cannot prepare the scripts: ") + error.what());
        return false;
    }
    built_ = job.output;
    log("Compiling scripts...");
    output_.clear();
    std::string error = "there is no C compiler. See Help > Set up tools";
    if (job.args.empty() || !process_.start(job.args, job.folder, true, error)) {
        failed_ = wanted_;
        log("Cannot run the compiler: " + error);
    }
    return false;
}

void ScriptLibrary::poll(const Log& log)
{
    if (!process_.running()) return;
    int code = 0;
    if (!process_.poll(output_, code)) return;

    for (std::size_t at = 0; at < output_.size();) {
        std::size_t end = output_.find('\n', at);
        if (end == std::string::npos) end = output_.size();
        std::string line = output_.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) log(line);
    }
    if (code != 0) {
        failed_ = wanted_;
        log("Scripts did not compile.");
        return;
    }
    finish(log);
}

void ScriptLibrary::finish(const Log& log)
{
    const fs::path built = built_;
    const fs::path host = built.parent_path();
    unload();
    try {
        if (!fs::exists(built)) throw std::runtime_error("the build produced no library");
        // A copy, so the next build can overwrite the original while this one is loaded.
        const fs::path copy = host / ("loaded_" + wanted_ + built.extension().string());
        std::error_code ec;
        for (const auto& old : fs::directory_iterator(host))
            if (old.path().filename().string().rfind("loaded_", 0) == 0) fs::remove(old.path(), ec);
        fs::copy_file(built, copy, fs::copy_options::overwrite_existing);
        object_ = SDL_LoadObject(utf8(copy).c_str());
        if (!object_) throw std::runtime_error(SDL_GetError());
        const auto abi = reinterpret_cast<unsigned (*)()>(SDL_LoadFunction(object_, "p2e_script_abi"));
        const auto table = reinterpret_cast<const P2eBehaviour*>(SDL_LoadFunction(object_, "p2e_behaviours"));
        const auto count = reinterpret_cast<const std::uint32_t*>(SDL_LoadFunction(object_, "p2e_behaviour_count"));
        if (!table || !count) throw std::runtime_error("no script file registers behaviours with P2E_REGISTER");
        if (!abi || abi() != expectedAbi()) throw std::runtime_error("the engine sources are newer than this editor; rebuild the editor");
        behaviours_ = table;
        count_ = *count;
        loaded_ = wanted_;
        failed_.clear();
        log("Scripts loaded: " + std::to_string(count_) + " behaviour(s).");
    } catch (const std::exception& error) {
        unload();
        failed_ = wanted_;
        log(std::string("Cannot load the scripts: ") + error.what());
    }
}

void ScriptLibrary::unload()
{
    behaviours_ = nullptr;
    count_ = 0;
    loaded_.clear();
    if (object_) SDL_UnloadObject(object_);
    object_ = nullptr;
}

void ScriptLibrary::shutdown()
{
    process_.kill();
    unload();
}

FileStorage::FileStorage(fs::path folder) : folder_(std::move(folder))
{
    table_.ctx = this;
    table_.read = [](void* ctx, const char* name, void* data, int capacity) -> int {
        const fs::path file = static_cast<FileStorage*>(ctx)->folder_ / name;
        try {
            if (!fs::exists(file)) return 0;
            const std::string bytes = readFile(file);
            const int n = static_cast<int>(std::min<std::size_t>(bytes.size(), static_cast<std::size_t>(capacity)));
            std::memcpy(data, bytes.data(), static_cast<std::size_t>(n));
            return n;
        } catch (const std::exception&) {
            return -P2E_SAVE_IO_ERROR;
        }
    };
    table_.write = [](void* ctx, const char* name, const void* data, int size) -> int {
        const fs::path& folder = static_cast<FileStorage*>(ctx)->folder_;
        try {
            fs::create_directories(folder);
            writeFileAtomic(folder / name, std::string(static_cast<const char*>(data), static_cast<std::size_t>(size)));
            return 0;
        } catch (const std::exception&) {
            return -P2E_SAVE_IO_ERROR;
        }
    };
}

const char* saveStatusName(std::uint32_t status)
{
    static const char* const names[] = {"nothing yet", "done", "the slot is empty", "the save is damaged",
                                        "no storage", "storage is full", "read or write failed"};
    return status < sizeof names / sizeof names[0] ? names[status] : "unknown";
}

} // namespace p2e
