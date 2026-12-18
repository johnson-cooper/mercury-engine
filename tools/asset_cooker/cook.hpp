// Turns a project + scene into a runtime PAK. Deterministic: same input, same bytes.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "project.hpp"
#include "p2e/runtime.h"

namespace p2e {

struct CookedAsset {
    Id id;
    std::string name;
    std::size_t bytes;
};

struct CookedSector {
    Id entity;
    std::string name;
    std::size_t bytes = 0;        // its group: meshes and textures only it uses
    std::size_t textureBytes = 0; // GS pages and palettes of those textures
};

struct CookedScene {
    std::uint32_t entry;          // index in the PAK
    std::string path;             // relative to the project root
    std::vector<Id> entities;     // entity ID at each index of the cooked scene
    // What the console sets aside for it beside the resident part.
    std::size_t groupBytes = 0;      // the scene's own group
    std::size_t textureBytes = 0;    // GS memory of its own textures, sectors apart
    int sectorSlots = 0;             // 0 without sectors
    std::vector<CookedSector> sectors;
    // The largest sector, which sizes every slot.
    std::size_t slotBytes() const
    {
        std::size_t most = 0;
        for (const auto& s : sectors) most = most < s.bytes ? s.bytes : most;
        return most;
    }
    std::size_t slotTextureBytes() const
    {
        std::size_t most = 0;
        for (const auto& s : sectors) most = most < s.textureBytes ? s.textureBytes : most;
        return most;
    }
};

struct CookResult {
    std::vector<std::uint8_t> pak;
    std::vector<CookedAsset> assets; // in PAK entry order, scene first
    std::vector<std::string> warnings;
    // The desktop preview still works, but the PS2 runtime would refuse to run this.
    std::vector<std::string> blockers;
    std::size_t textureBytes = 0;    // GS memory of the scene that needs most, whole pages
    std::size_t soundBytes = 0;      // SPU2 memory
    std::vector<Id> entities;        // entity ID at each index of the start scene
    std::vector<CookedScene> scenes; // the start scene first
    std::set<std::string> behaviours; // script behaviour names used by any of them
    // What the console holds in memory: the resident part, then one scene's
    // group at a time. Streamed sounds stay in the file.
    std::size_t residentBytes = 0, largestGroupBytes = 0, streamedBytes = 0;
    // Models drawn from an atlas (contract C19), with its GS memory.
    std::map<Id, std::size_t> atlases;
};

struct ModelSurfaces;
struct ModelAtlas;
// Cooked asset blobs by ID, and what was read of models with several textures.
// Clear it when asset files or their settings change.
struct CookCache {
    std::map<Id, std::vector<std::uint8_t>> blobs;
    std::map<Id, std::shared_ptr<const ModelSurfaces>> models;
    std::map<Id, std::shared_ptr<const ModelAtlas>> atlases;
    void clear()
    {
        blobs.clear();
        models.clear();
        atlases.clear();
    }
};

// Cooks what the scene references, including scenes its triggers lead to.
// `scenePath` is where `scene` lives (default: the project's startup scene), so
// that links back to it use `scene` rather than the file. Throws std::runtime_error.
CookResult cook(const Project& project, const Scene& scene, CookCache* cache = nullptr, const std::string& scenePath = {},
                std::optional<std::string_view> gameDataSource = std::nullopt);

// The navigation cooker's static floor and walker clearance queries.
bool navigationFloor(const P2eWorld& world, float x, float top, float z, float reach, float& y, float& up);
bool navigationClear(const P2eWorld& world, const P2eFpsPlayer& body, float ax, float az, float bx, float bz, float feet);

// Throws a record-qualified diagnostic for invalid source.
void validateGameData(std::string_view source);

} // namespace p2e
