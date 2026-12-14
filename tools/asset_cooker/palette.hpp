// Reduces an image to an indexed texture's colour table. Deterministic.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace p2e {

struct Indexed {
    std::vector<std::uint32_t> palette; // RGBA8 bytes as stored, at most `capacity`
    std::vector<std::uint8_t> indices;  // one per pixel
    std::size_t colors = 0;             // distinct colours in the source
    bool exact() const { return colors == palette.size(); }
};

// Exact when the image has at most `capacity` colours, otherwise median cut.
Indexed indexImage(const std::uint8_t* rgba, std::size_t pixels, std::size_t capacity);

} // namespace p2e
