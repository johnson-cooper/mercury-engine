// The atlas that a glTF model with several base colour images is drawn from
// (contract C19). Host only.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "mesh.hpp"

namespace p2e {

// A cell is a power of two on each side; its outermost texels repeat the edge of
// the image inside, so that bilinear filtering does not reach a neighbour.
constexpr int kAtlasBorder = 1;

struct Atlas {
    struct Cell {
        int x, y, width, height; // the border included
    };
    int width = 0, height = 0;
    std::vector<Cell> cells;           // one per image, then the white one
    std::vector<std::uint64_t> images; // the content of each cell but the white one
    int white = -1;                    // the cell for parts without an image
    Bytes rgba;                        // alpha 0..255
};

// Builds the atlas of `surfaces`. `note` gets a sentence if the cells were
// halved. False, with the reason in `why`, if it cannot be built.
bool buildAtlas(const Surfaces& surfaces, Atlas& out, std::string& note, std::string& why);
// Moves the UVs of `vertices`, whose surfaces these are, into the cells. False,
// with the reason in `why`, if the atlas cannot show them; `vertices` are then
// partly moved.
bool mapToAtlas(const Atlas& atlas, const Surfaces& surfaces, std::vector<Vertex>& vertices, std::string& why);

// Box filter over each destination texel's source area (nearest when enlarging).
void boxResize(const std::uint8_t* rgba, int width, int height, std::uint8_t* out, int outWidth, int outHeight);
int powerOfTwo(int size); // at least 8, at most the largest texture side

} // namespace p2e
