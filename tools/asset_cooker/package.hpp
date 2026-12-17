// Turns a built ELF and a cooked PAK into something a console can start: a folder
// for USB, memory card or MMCE, or a bootable ISO image.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace p2e {

struct GamePackage {
    std::filesystem::path elf; // built by PS2Build for this project's scripts
    std::filesystem::path pak; // cooked from the same project
    std::string title;
    // License texts of what the ELF links, as (name in the output, source file).
    // findSdkNotices() gives those of the installed PS2Build.
    std::vector<std::pair<std::string, std::filesystem::path>> notices;
    // The project has the network feature: NETWORK.CFG goes beside the game.
    bool network = false;
    // The project's own settings file. Empty: the template, which the player
    // fills in; an export never replaces one already there with it.
    std::filesystem::path networkFile;
};

// NETWORK.CFG with no server set.
std::string networkTemplate();

// The license texts of the PS2SDK parts the runtime embeds, from the PS2Build
// install on PATH (or P2E_PS2BUILD's). Empty when they cannot be found.
std::vector<std::pair<std::string, std::filesystem::path>> findSdkNotices();

// CLI preflight for a supplied PS2 ELF. Throws if its loader cannot accept
// the cooked version and module requirements. Opens the ELF read-only.
void verifyExportElf(const std::filesystem::path& elf, std::uint32_t version, std::uint32_t requiredModules);

// GAME.ELF, GAME.PAK, README.TXT, the licenses and, with the network feature,
// NETWORK.CFG in `out`, which is created.
// Files of those names are replaced; others are left alone. Throws on failure.
void exportFolder(const GamePackage& game, const std::filesystem::path& out);

// The same files and SYSTEM.CNF in an ISO 9660 image. Throws on failure.
void exportIso(const GamePackage& game, const std::filesystem::path& iso);

} // namespace p2e
