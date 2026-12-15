// Shared by the core tests (runtime through the cooker). One p2e_tests program,
// one file per area; each area is a function declared in areas.hpp.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <random>

#include "../support/check.hpp"
#include "cook.hpp"
#include "p2e/game.h"
#include "p2e/runtime.h"
#include "p2e/save.h"

namespace fs = std::filesystem;

struct Recorder {
    int cameras = 0, meshes = 0, sprites = 0, rotated = 0;
    bool outside = false; // a quad left the canvas
    bool blended = false, unordered = false;
    std::uint32_t culled = 0;
};

void draw(const P2eWorld& world, Recorder& rec);
// Runs a few steps of the start scene and draws it once. With behaviours, they
// are bound first; the fuzzer uses that to reach the script paths.
int runFrames(const P2ePak& pak, Recorder& rec, const P2eBehaviour* behaviours = nullptr, std::uint32_t count = 0);
// Random corruption either fails cleanly or stays memory-safe. Build with
// -DP2E_ASAN=ON to have out-of-bounds reads detected.
void fuzz(const std::vector<std::uint8_t>& original, int rounds, const P2eBehaviour* behaviours = nullptr,
          std::uint32_t count = 0);
