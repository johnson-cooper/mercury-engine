#include "extensions.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <set>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "cook.hpp" // readFile, writeFileAtomic

namespace fs = std::filesystem;
using nlohmann::json;

namespace p2e {
namespace {

constexpr std::size_t kManifestBytes = 64 * 1024, kFolderBytes = 32 * 1024 * 1024, kFolderFiles = 512;
constexpr std::size_t kEntries = 32, kArguments = 64, kExtensions = 64;

[[noreturn]] void fail(const std::string& what) { throw std::runtime_error(what); }

std::string utf8(const fs::path& p)
{
    const auto u = p.generic_u8string();
    return {u.begin(), u.end()};
}

fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct Sha256 {
    std::array<std::uint32_t, 8> h{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    unsigned char block[64]{};
    std::uint64_t size = 0;

    static std::uint32_t rotate(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

    void compress()
    {
        static constexpr std::uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        std::uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = static_cast<std::uint32_t>(block[4 * i]) << 24 | static_cast<std::uint32_t>(block[4 * i + 1]) << 16 |
                   static_cast<std::uint32_t>(block[4 * i + 2]) << 8 | block[4 * i + 3];
        for (int i = 16; i < 64; i++) {
            const std::uint32_t a = w[i - 15], b = w[i - 2];
            w[i] = w[i - 16] + (rotate(a, 7) ^ rotate(a, 18) ^ (a >> 3)) + w[i - 7] + (rotate(b, 17) ^ rotate(b, 19) ^ (b >> 10));
        }
        auto v = h;
        for (int i = 0; i < 64; i++) {
            const std::uint32_t t1 = v[7] + (rotate(v[4], 6) ^ rotate(v[4], 11) ^ rotate(v[4], 25)) +
                                     ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
            const std::uint32_t t2 = (rotate(v[0], 2) ^ rotate(v[0], 13) ^ rotate(v[0], 22)) +
                                     ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            v = {t1 + t2, v[0], v[1], v[2], v[3] + t1, v[4], v[5], v[6]};
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }

    void add(const std::string& bytes)
    {
        for (const char c : bytes) {
            block[size++ % 64] = static_cast<unsigned char>(c);
            if (size % 64 == 0) compress();
        }
    }

    std::string hex()
    {
        const std::uint64_t bits = size * 8;
        add(std::string(1, '\x80'));
        while (size % 64 != 56) add(std::string(1, '\0'));
        for (int i = 56; i >= 0; i -= 8) add(std::string(1, static_cast<char>(bits >> i)));
        static const char digits[] = "0123456789abcdef";
        std::string out;
        for (const std::uint32_t v : h)
            for (int i = 28; i >= 0; i -= 4) out += digits[(v >> i) & 15];
        return out;
    }
};

// Every file counts, so that changing any of them asks for approval again.
std::string hashFolder(const fs::path& folder)
{
    std::vector<fs::path> files;
    for (const auto& entry : fs::recursive_directory_iterator(folder)) {
        if (entry.is_symlink()) fail("Links are not allowed: " + utf8(entry.path().filename()));
        if (entry.is_directory()) continue;
        if (!entry.is_regular_file()) fail("Not a file: " + utf8(entry.path().filename()));
        files.push_back(entry.path());
        if (files.size() > kFolderFiles) fail("More than " + std::to_string(kFolderFiles) + " files.");
    }
    std::sort(files.begin(), files.end());
    Sha256 hash;
    std::size_t total = 0;
    for (const auto& file : files) {
        total += static_cast<std::size_t>(fs::file_size(file));
        if (total > kFolderBytes) fail("Larger than 32 MiB.");
        const std::string bytes = readFile(file);
        hash.add(utf8(fs::relative(file, folder)) + '\0' + std::to_string(bytes.size()) + '\0');
        hash.add(bytes);
    }
    return hash.hex();
}

std::string text(const json& j, const char* key, std::size_t limit, bool required)
{
    if (!j.contains(key)) {
        if (required) fail(std::string("\"") + key + "\" is missing.");
        return {};
    }
    const std::string value = j.at(key).get<std::string>();
    if (value.size() > limit || (required && value.empty())) fail(std::string("\"") + key + "\" is empty or too long.");
    return value;
}

std::vector<std::string> arguments(const json& j)
{
    if (!j.is_array() || j.empty() || j.size() > kArguments) fail("\"run\" must be a list: the program, then its arguments.");
    std::vector<std::string> out;
    for (const auto& a : j) {
        out.push_back(a.get<std::string>());
        if (out.back().size() > 1024 || out.back().find('\0') != std::string::npos) fail("An argument is not usable.");
    }
    if (out.front().empty()) fail("\"run\" has no program.");
    return out;
}

const json& list(const json& j, const char* key)
{
    static const json none = json::array();
    if (!j.contains(key)) return none;
    if (!j.at(key).is_array() || j.at(key).size() > kEntries) fail(std::string("\"") + key + "\" must be a short list.");
    return j.at(key);
}

bool isAssetExtension(const std::string& e)
{
    static const std::set<std::string> known{".png", ".bmp", ".tga", ".jpg", ".jpeg", ".obj", ".gltf", ".glb", ".wav", ".ttf"};
    return known.count(e) != 0;
}

void readManifest(Extension& x)
{
    const fs::path file = x.folder / "extension.json";
    if (fs::file_size(file) > kManifestBytes) fail("extension.json is larger than 64 KiB.");
    const json j = json::parse(readFile(file));
    const int api = j.value("api", 0);
    if (api > kExtensionApi) fail("Needs a newer Mercury Engine (extension API " + std::to_string(api) + ").");
    if (api != kExtensionApi) fail("\"api\" must be " + std::to_string(kExtensionApi) + ".");
    x.name = text(j, "name", 64, true);
    x.version = text(j, "version", 32, false);
    x.description = text(j, "description", 512, false);
    for (const auto& c : list(j, "commands")) x.commands.push_back({text(c, "title", 64, true), arguments(c.at("run"))});
    for (const auto& i : list(j, "importers")) {
        ExtensionImporter importer;
        for (const auto& e : list(i, "extensions")) {
            const std::string extension = lower(e.get<std::string>());
            if (extension.size() < 2 || extension.size() > 16 || extension[0] != '.') fail("An importer extension must look like \".ext\".");
            if (isAssetExtension(extension)) fail(extension + " files are imported by the engine itself.");
            importer.extensions.push_back(extension);
        }
        if (importer.extensions.empty()) fail("An importer names no extensions.");
        importer.produces = lower(text(i, "produces", 16, true));
        if (!isAssetExtension(importer.produces)) fail("\"produces\" must be an asset type the engine imports.");
        importer.run = arguments(i.at("run"));
        x.importers.push_back(std::move(importer));
    }
    for (const auto& step : list(j, "afterExport")) x.afterExport.push_back(arguments(step));
    if (x.commands.empty() && x.importers.empty() && x.afterExport.empty()) fail("It adds nothing.");
}

// One approval per line: the hash, a space, the folder.
std::string approval(const Extension& x) { return x.hash + " " + utf8(fs::absolute(x.folder).lexically_normal()); }

std::vector<std::string> approvals(const fs::path& settings)
{
    std::vector<std::string> lines;
    if (settings.empty() || !fs::exists(settings / "extensions.trusted")) return lines;
    std::istringstream in(readFile(settings / "extensions.trusted"));
    for (std::string line; std::getline(in, line) && lines.size() < kExtensions * 4;)
        if (!line.empty()) lines.push_back(line);
    return lines;
}

} // namespace

std::string sha256(const std::string& bytes)
{
    Sha256 hash;
    hash.add(bytes);
    return hash.hex();
}

Extension loadExtension(const fs::path& folder)
{
    Extension x;
    x.folder = folder;
    x.name = utf8(folder.filename());
    try {
        x.hash = hashFolder(folder);
        readManifest(x);
    } catch (const std::exception& error) {
        x.problem = error.what();
        x.commands.clear();
        x.importers.clear();
        x.afterExport.clear();
    }
    return x;
}

std::vector<Extension> findExtensions(const fs::path& projectRoot, const fs::path& settings)
{
    std::vector<Extension> out;
    for (const fs::path& base : {projectRoot, settings}) {
        std::error_code ec;
        if (base.empty()) continue;
        std::vector<fs::path> folders;
        for (fs::directory_iterator it(base / "extensions", ec), end; !ec && it != end; it.increment(ec))
            if (it->is_directory(ec) && fs::exists(it->path() / "extension.json", ec)) folders.push_back(it->path());
        std::sort(folders.begin(), folders.end());
        for (const auto& folder : folders) {
            if (out.size() == kExtensions) break;
            out.push_back(loadExtension(folder));
        }
    }
    std::vector<std::string> trusted;
    try {
        trusted = approvals(settings);
    } catch (const std::exception&) {
        // Unreadable approvals approve nothing.
    }
    for (auto& x : out)
        x.enabled = x.problem.empty() && std::find(trusted.begin(), trusted.end(), approval(x)) != trusted.end();
    return out;
}

void enableExtension(Extension& x, const fs::path& settings, bool enable)
{
    if (settings.empty()) fail("There is nowhere to remember this.");
    if (enable && !x.problem.empty()) fail(x.name + " cannot be enabled: " + x.problem);
    std::vector<std::string> lines = approvals(settings);
    const std::string path = utf8(fs::absolute(x.folder).lexically_normal());
    // Drop any earlier approval of this folder, whatever it held then.
    std::erase_if(lines, [&](const std::string& line) { return line.size() > 65 && line.substr(65) == path; });
    if (enable) lines.push_back(approval(x));
    std::string out;
    for (const auto& line : lines) out += line + "\n";
    fs::create_directories(settings);
    writeFileAtomic(settings / "extensions.trusted", out);
    x.enabled = enable;
}

bool unchanged(const Extension& x)
{
    try {
        return hashFolder(x.folder) == x.hash;
    } catch (const std::exception&) {
        return false;
    }
}

std::vector<std::string> expandCommand(const std::vector<std::string>& run, const std::map<std::string, std::string>& values)
{
    std::vector<std::string> out;
    for (const auto& argument : run) {
        std::string result;
        for (std::size_t at = 0; at < argument.size();) {
            const std::size_t close = argument[at] == '{' ? argument.find('}', at) : std::string::npos;
            const auto value = close == std::string::npos ? values.end() : values.find(argument.substr(at + 1, close - at - 1));
            if (value == values.end()) {
                result += argument[at++];
            } else {
                result += value->second; // not expanded again
                at = close + 1;
            }
        }
        out.push_back(std::move(result));
    }
    if (out.empty()) fail("No program to run.");
    // Windows runs batch files through cmd.exe, which would read the arguments as
    // commands. It also ignores trailing dots and spaces in names.
    const std::string program = out.front();
    const std::string extension = lower(utf8(fromUtf8(program).extension()));
    if (extension == ".bat" || extension == ".cmd" || program.back() == '.' || program.back() == ' ')
        fail("Extensions cannot run " + program + ".");
    return out;
}

} // namespace p2e
