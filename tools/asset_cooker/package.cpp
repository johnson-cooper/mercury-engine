#include "package.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace fs = std::filesystem;

namespace p2e {
namespace {

constexpr std::uint32_t kSector = 2048;

std::string show(const fs::path& p)
{
    const auto u = p.u8string();
    return {u.begin(), u.end()};
}

std::string slurp(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot read " + show(file));
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::string crlf(const std::string& text)
{
    std::string out;
    for (const char c : text) {
        if (c == '\r') continue;
        if (c == '\n') out += '\r';
        out += c;
    }
    return out;
}

std::string readme(const GamePackage& game)
{
    return crlf(game.title + R"(

GAME.ELF is the game and GAME.PAK its data. Keep them in the same folder.

USB stick (FAT32 or exFAT): copy both files into a folder and start
mass:/<folder>/GAME.ELF from your homebrew launcher.
Memory card: copy the folder to the card and start mc0:/<folder>/GAME.ELF.
MMCE (SD2PSX, MemCard PRO2 and similar): copy the folder to its SD card and
start mmce0:/<folder>/GAME.ELF or mmce1:/<folder>/GAME.ELF.
PCSX2: enable the host filesystem, then run GAME.ELF.
ISO image: burn or load it as your setup allows. A console runs a burned disc
only with a modification or a disc-launching exploit.

How far each of these has been tried is written down by the engine you built
with; an export is not by itself a test on your console.

LICENSES.TXT holds the licenses of the software linked into GAME.ELF. Ship it
with the game.
)");
}

std::string licenses(const GamePackage& game)
{
    std::string out = "Licenses of software linked into GAME.ELF\n"
                      "\n==== Mercury Engine runtime (MPL 2.0) ====\n\n"
                      "GAME.ELF includes the Mercury Engine runtime, which is subject to the terms of the\n"
                      "Mozilla Public License, v. 2.0. A copy of the license is at https://mozilla.org/MPL/2.0/\n"
                      "and the source code at https://github.com/johnson-cooper/mercury-engine. If the makers\n"
                      "of this game changed engine files, those files are available from them.\n";
    if (game.notices.empty())
        out += "\nThe PS2SDK license text was not found on the machine that exported this game.\n"
               "Add it before giving the game to anyone: it is in the licenses folder of PS2Build.\n";
    for (const auto& [name, file] : game.notices) out += "\n==== " + name + " ====\n\n" + slurp(file);
    return crlf(out);
}

void check(const GamePackage& game)
{
    for (const auto* file : {&game.elf, &game.pak})
        if (!fs::is_regular_file(*file)) throw std::runtime_error("Missing " + show(*file));
}

/* --- ISO 9660 ------------------------------------------------------------- */

void both16(std::uint8_t* at, std::uint16_t v)
{
    at[0] = static_cast<std::uint8_t>(v);
    at[1] = static_cast<std::uint8_t>(v >> 8);
    at[2] = at[1];
    at[3] = at[0];
}

void little32(std::uint8_t* at, std::uint32_t v)
{
    for (int i = 0; i < 4; i++) at[i] = static_cast<std::uint8_t>(v >> (8 * i));
}

void big32(std::uint8_t* at, std::uint32_t v)
{
    for (int i = 0; i < 4; i++) at[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i));
}

void both32(std::uint8_t* at, std::uint32_t v)
{
    little32(at, v);
    big32(at + 4, v);
}

void padded(std::uint8_t* at, std::size_t width, const std::string& text)
{
    for (std::size_t i = 0; i < width; i++) at[i] = static_cast<std::uint8_t>(i < text.size() ? text[i] : ' ');
}

// A directory record; `name` is "\0" or "\1" for the directory and its parent.
std::size_t record(std::uint8_t* at, const std::string& name, std::uint32_t sector, std::uint32_t bytes, bool directory)
{
    const std::size_t length = 33 + name.size() + (name.size() % 2 ? 0 : 1);
    at[0] = static_cast<std::uint8_t>(length);
    both32(at + 2, sector);
    both32(at + 10, bytes);
    at[18] = 100; // 2000-01-01, so that the same input gives the same image
    at[19] = at[20] = 1;
    at[25] = directory ? 2 : 0;
    both16(at + 28, 1);
    at[32] = static_cast<std::uint8_t>(name.size());
    std::copy(name.begin(), name.end(), at + 33);
    return length;
}

struct Entry {
    std::string name;
    std::string text; // used when `source` is empty
    fs::path source;
    std::uint32_t bytes = 0, sector = 0;
};

} // namespace

std::vector<std::pair<std::string, fs::path>> findSdkNotices()
{
    std::vector<fs::path> folders;
    if (const char* tool = std::getenv("P2E_PS2BUILD")) folders.push_back(fs::path(tool).parent_path());
    if (const char* search = std::getenv("PATH")) {
#ifdef _WIN32
        constexpr char separator = ';';
#else
        constexpr char separator = ':';
#endif
        std::stringstream list(search);
        for (std::string folder; std::getline(list, folder, separator);)
            if (!folder.empty()) folders.emplace_back(folder);
    }
    // Where its installer puts it, for a PATH that predates the install.
    if (const char* folder = std::getenv("PS2BUILD_INSTALL_DIR")) folders.emplace_back(folder);
#ifdef _WIN32
    if (const char* local = std::getenv("LOCALAPPDATA")) folders.push_back(fs::path(local) / "ps2build");
#else
    if (const char* home = std::getenv("HOME")) folders.push_back(fs::path(home) / ".local" / "share" / "ps2build");
#endif
    for (const fs::path& folder : folders) {
        std::error_code ec;
        if (!fs::is_regular_file(folder / "ps2build.exe", ec) && !fs::is_regular_file(folder / "ps2build", ec)) continue;
        const fs::path core = folder / "licenses" / "core" / "LICENSE";
        if (!fs::is_regular_file(core, ec)) continue;
        std::vector<std::pair<std::string, fs::path>> out{{"PS2SDK (AFL 2.0)", core}};
        const fs::path mmceman = folder / "licenses" / "world" / "mmceman" / "LICENSE";
        if (fs::is_regular_file(mmceman, ec)) out.emplace_back("mmceman (MIT)", mmceman);
        return out;
    }
    return {};
}

void exportFolder(const GamePackage& game, const fs::path& out)
{
    check(game);
    fs::create_directories(out);
    const auto copy = [&](const fs::path& from, const char* name) {
        const fs::path to = out / name;
        std::error_code ec;
        if (fs::equivalent(from, to, ec)) return;
        fs::copy_file(from, to, fs::copy_options::overwrite_existing);
    };
    const auto write = [&](const char* name, const std::string& text) {
        std::ofstream file(out / name, std::ios::binary);
        file << text;
        if (!file) throw std::runtime_error("Cannot write " + show(out / name));
    };
    copy(game.elf, "GAME.ELF");
    copy(game.pak, "GAME.PAK");
    write("README.TXT", readme(game));
    write("LICENSES.TXT", licenses(game));
}

void exportIso(const GamePackage& game, const fs::path& iso)
{
    check(game);
    // In the order ISO 9660 wants them: by name.
    std::array<Entry, 5> files{{
        {"GAME.ELF;1", {}, game.elf},
        {"GAME.PAK;1", {}, game.pak},
        {"LICENSES.TXT;1", licenses(game), {}},
        {"README.TXT;1", readme(game), {}},
        {"SYSTEM.CNF;1", "BOOT2 = cdrom0:\\GAME.ELF;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n", {}},
    }};
    // Sectors 0-15 empty, then the volume descriptor, its terminator, the two
    // path tables and the root directory.
    constexpr std::uint32_t kDescriptor = 16, kPathLittle = 18, kPathBig = 19, kRoot = 20;
    std::uint32_t sector = kRoot + 1;
    for (Entry& e : files) {
        const std::uint64_t bytes = e.source.empty() ? e.text.size() : fs::file_size(e.source);
        if (bytes > 0x7fffffffu) throw std::runtime_error(e.name + " is too large for the image.");
        e.bytes = static_cast<std::uint32_t>(bytes);
        e.sector = sector;
        sector += (e.bytes + kSector - 1) / kSector;
    }
    const std::uint32_t total = sector;

    std::vector<std::uint8_t> head((kRoot + 1) * std::size_t(kSector), 0);
    std::uint8_t* d = head.data() + kDescriptor * kSector;
    d[0] = 1;
    std::copy_n("CD001", 5, d + 1);
    d[6] = 1;
    padded(d + 8, 32, "PLAYSTATION");
    padded(d + 40, 32, "PS2GAME");
    both32(d + 80, total);
    both16(d + 120, 1);
    both16(d + 124, 1);
    both16(d + 128, kSector);
    both32(d + 132, 10); // path table: the root alone
    little32(d + 140, kPathLittle);
    big32(d + 148, kPathBig);
    record(d + 156, std::string(1, '\0'), kRoot, kSector, true);
    padded(d + 190, 128 * 4, "");
    padded(d + 574, 128, "PLAYSTATION");
    padded(d + 702, 37 * 3, "");
    for (int i = 0; i < 4; i++) { // no creation, change or expiry dates
        std::fill_n(d + 813 + 17 * i, 16, std::uint8_t('0'));
    }
    d[881] = 1;
    std::uint8_t* end = head.data() + (kDescriptor + 1) * kSector;
    end[0] = 255;
    std::copy_n("CD001", 5, end + 1);
    end[6] = 1;
    for (const bool big : {false, true}) {
        std::uint8_t* t = head.data() + (big ? kPathBig : kPathLittle) * kSector;
        t[0] = 1; // name length; the name is one zero byte
        (big ? big32 : little32)(t + 2, kRoot);
        t[big ? 7 : 6] = 1; // the root is its own parent
    }
    std::uint8_t* root = head.data() + kRoot * kSector;
    root += record(root, std::string(1, '\0'), kRoot, kSector, true);
    root += record(root, std::string(1, '\1'), kRoot, kSector, true);
    for (const Entry& e : files) root += record(root, e.name, e.sector, e.bytes, false);

    if (iso.has_parent_path()) fs::create_directories(iso.parent_path());
    // Written beside the target and renamed, so a failure leaves no half image.
    fs::path partial = iso;
    partial += ".partial";
    {
        std::ofstream out(partial, std::ios::binary);
        out.write(reinterpret_cast<const char*>(head.data()), static_cast<std::streamsize>(head.size()));
        std::vector<char> buffer(64 * kSector);
        for (const Entry& e : files) {
            std::uint64_t left = e.bytes;
            if (e.source.empty()) {
                out.write(e.text.data(), static_cast<std::streamsize>(e.text.size()));
            } else {
                std::ifstream in(e.source, std::ios::binary);
                while (left) {
                    const auto n = static_cast<std::streamsize>(std::min<std::uint64_t>(left, buffer.size()));
                    if (!in.read(buffer.data(), n)) throw std::runtime_error("Cannot read " + show(e.source));
                    out.write(buffer.data(), n);
                    left -= static_cast<std::uint64_t>(n);
                }
            }
            const std::uint32_t tail = e.bytes % kSector;
            if (tail) {
                const std::array<char, kSector> zero{};
                out.write(zero.data(), kSector - tail);
            }
        }
        out.flush();
        if (!out) throw std::runtime_error("Cannot write " + show(iso));
    }
    fs::rename(partial, iso);
}

} // namespace p2e
