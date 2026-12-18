// The skeleton and clips of a skinned glTF file, cooked as contract C15 asks.
// Host only.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "blob.hpp"
#include "mesh.hpp"
#include "p2e/format.h"

namespace p2e {

struct SkinImport {
    // Why the engine cannot animate the file (a limit, or something the profile
    // refuses), in words that follow the asset's name. Empty if it can.
    std::string problem;
    bool skinned = false; // the file has a skin, whether or not it can be animated
    std::vector<std::string> clips; // their names, as in the file
    std::vector<P2eSkinJoint> joints; // parents first
    std::vector<std::string> jointNames; // in that order; "joint<n>" for one the file does not name
    std::size_t jointCount = 0; // source count, even when the profile refuses it
    std::size_t roots = 0;               // joints without a parent joint
    std::vector<std::uint8_t> remap;  // the file's joint numbers to those above
    std::vector<std::uint32_t> frames; // per clip
    std::vector<std::int16_t> rotations; // per frame and joint: x, y, z, w
    std::vector<float> translations;     // per frame and joint
};

// Throws std::runtime_error for a damaged file; `name` is used in the message.
SkinImport loadSkin(const std::filesystem::path& file, const std::string& name);

// The cooked skin of a mesh whose vertex stream is `order` (from meshBlob,
// with the file's joint numbers). `skin` must have no problem.
Bytes skinBlob(const SkinImport& skin, const std::vector<Vertex>& order);

} // namespace p2e
