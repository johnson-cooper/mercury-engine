#pragma once

#include <algorithm>
#include <set>
#include <string_view>

#include "mesh.hpp"
#include "p2e/skin.h"

namespace p2e {

inline std::vector<std::string> materialWarnings(const MaterialSource& material)
{
    std::vector<std::string> warnings;
    if (material.images > 1)
        warnings.push_back(material.name + " uses " + std::to_string(material.images) +
                           " images. PS2 materials use one base colour image.");
    if (material.width > int(P2E_MAX_TEXTURE_SIZE) || material.height > int(P2E_MAX_TEXTURE_SIZE))
        warnings.push_back(material.image + " is " + std::to_string(material.width) + " x " + std::to_string(material.height) +
                           ". The PS2 texture dimension limit is " + std::to_string(P2E_MAX_TEXTURE_SIZE) + ".");
    return warnings;
}

inline std::string boneWarning(std::size_t joints)
{
    if (joints <= P2E_MAX_JOINTS) return {};
    return std::to_string(joints) + " bones exceed the skin limit of " + std::to_string(P2E_MAX_JOINTS) + ".";
}

inline bool clipReferenced(const std::string& clip, bool first, const std::set<std::string>& assigned,
                           const std::vector<std::string>& scripts)
{
    if (assigned.count(clip) || (first && assigned.count(""))) return true;
    const std::string literal = "\"" + clip + "\"";
    const std::string hash = std::to_string(p2e_hash(clip.c_str()));
    return std::any_of(scripts.begin(), scripts.end(), [&](std::string_view source) {
        return source.find(literal) != std::string_view::npos || source.find(hash) != std::string_view::npos;
    });
}

} // namespace p2e
