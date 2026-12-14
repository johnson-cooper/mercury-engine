// Turns a project + scene into a runtime PAK. Deterministic: same input, same bytes.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "project.hpp"

namespace p2e {

struct CookedAsset {
    Id id;
    std::string name;
    std::size_t bytes;
};

struct CookResult {
    std::vector<std::uint8_t> pak;
    std::vector<CookedAsset> assets; // in PAK entry order, scene first
    std::vector<std::string> warnings;
    // The desktop preview still works, but the PS2 runtime would refuse to run this.
    std::vector<std::string> blockers;
    std::size_t textureBytes = 0;    // GS memory, rounded to whole pages
    std::vector<Id> entities;        // entity ID at each cooked entity index
};

// Cooked asset blobs by ID. Clear it when asset files change.
using CookCache = std::map<Id, std::vector<std::uint8_t>>;

// Cooks only what the scene references. Throws std::runtime_error.
CookResult cook(const Project& project, const Scene& scene, CookCache* cache = nullptr);

} // namespace p2e
