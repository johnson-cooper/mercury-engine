// What a cooked project costs on the console, and what to do about it. Everything
// here is calculated from the cooked data (or read from the built ELF); nothing
// is a measurement.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "cook.hpp"

namespace p2e {

struct TextureUse {
    Id id;
    std::string name;
    std::uint32_t width, height, psm;
    std::size_t gsBytes;     // whole pages, without its CLUT
    std::size_t clutBlocks;
    std::size_t losslessBytes; // smallest format keeping every colour, palette included
    bool imported;             // its format can be changed
};
struct SoundUse {
    Id id;
    std::string name;
    std::size_t bytes; // SPU2 memory
    std::uint32_t rate;
    float seconds;
    bool loop, streamed; // streamed sounds take no SPU2 sample memory
};
struct MeshUse {
    Id id;
    std::string name;
    std::size_t bytes; // in the PAK
    std::uint32_t triangles;
};
// The first frame of a scene, as the portable runtime would submit it.
struct SceneUse {
    std::string path;
    std::size_t arenaBytes, bytes;
    std::uint32_t entities, triangles, visibleTriangles, culledMeshes, transparentDraws;
    std::uint32_t quads, rotatedSprites, textureSwitches, drawCalls;
    float overdraw; // 2D pixels drawn, in screens
    // With sectors (C20), what is set aside at scene load: the scene's own group
    // and textures, and `sectorSlots` slots each as large as the largest sector.
    int sectorSlots = 0;
    std::size_t groupBytes = 0, sceneTextureBytes = 0, slotBytes = 0, slotTextureBytes = 0;
    std::vector<CookedSector> sectors;
    // Particle emitters (C21) and the most particles they hold.
    std::uint32_t emitters = 0, particles = 0;
};

enum class Severity { Advice, Warning, Error };
struct Diagnostic {
    Severity severity;
    std::string text;
    std::string scene; // scene path to open, empty when it belongs to the project
    Id entity = 0;     // entity to select
    Id asset = 0;      // asset concerned
    bool offerAutoFormat = false; // of `asset`, or of every losslessAutoCandidates() when 0
};

struct BudgetReport {
    std::vector<TextureUse> textures; // largest first
    std::vector<SoundUse> sounds;     // largest first
    std::vector<MeshUse> meshes;      // most triangles first
    std::vector<SceneUse> scenes;
    std::vector<Diagnostic> diagnostics; // errors first
    // textureBytes and clutBytes are those of the scene that needs most GS memory.
    std::size_t textureBytes = 0, clutBytes = 0, soundBytes = 0, pakBytes = 0, arenaBytes = 0;
    std::size_t loadedBytes = 0, streamedBytes = 0; // held in memory at once; left in the file
    std::size_t saveBytes = 0; // largest possible save for any cooked scene
    std::size_t residentBytes = 0; // the part that stays in memory
    std::size_t sectorTextureBytes = 0; // the sector slots' share of that scene's GS memory
    std::uint32_t emitters = 0, particles = 0; // of the scene with the most particles
    bool fits() const; // no errors
};

// Imported textures that the auto format would shrink without changing a pixel.
std::vector<Id> losslessAutoCandidates(const BudgetReport& report);

BudgetReport analyzeBudget(const Project& project, const CookResult& cooked);

// Loaded size of a 32-bit MIPS ELF, from its section headers.
struct ElfFootprint {
    std::size_t text = 0, data = 0, bss = 0;
    std::size_t total() const { return text + data + bss; }
};
std::optional<ElfFootprint> elfFootprint(const std::string& bytes);

constexpr std::size_t kEeBytes = 32u * 1024 * 1024;
struct EeEntry {
    std::string label;
    std::size_t bytes;
    const char* basis; // where the number comes from
};
// How EE memory is divided. Without an ELF only the fixed capacities are listed.
std::vector<EeEntry> eeLayout(const std::optional<ElfFootprint>& elf);
// Warns when the built program leaves less free memory than the profile reserves.
std::optional<Diagnostic> checkEeReserve(const BudgetProfile& profile, const ElfFootprint& elf);

struct Capture;
// Warns about frames the game reported as late or over the profile's frame time.
// `cooked` maps the report's scene numbers back to scene paths.
std::vector<Diagnostic> checkMeasured(const BudgetProfile& profile, const Capture& capture, const CookResult& cooked);

} // namespace p2e
