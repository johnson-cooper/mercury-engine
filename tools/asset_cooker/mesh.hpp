// Mesh import (OBJ, glTF, GLB), cooked geometry, vertex light baking and the
// static collision grid. Host only; all of these throw std::runtime_error.
#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "blob.hpp"
#include "p2e/runtime.h"

namespace p2e {

// Triangle lists, counter-clockwise from the front.
struct Vertex {
    std::array<float, 3> position{0, 0, 0};
    std::array<float, 2> uv{0, 0};
    std::array<float, 3> normal{0, 0, 0};
    std::array<std::uint8_t, 4> color{255, 255, 255, 255};
    // Of a skinned glTF mesh: the two joints and their shares of 255.
    std::array<std::uint8_t, 2> joints{0, 0}, weights{255, 0};
};
using Triangle = std::array<float, 9>; // corners a, b, c

std::vector<Vertex> cubeVertices();
// `name` is used in messages and warnings.
std::vector<Vertex> loadMesh(const std::filesystem::path& file, const std::string& name, std::vector<std::string>& warnings);

// Triangles are sorted so that each batch is spatially compact. `colors` keeps
// the colour stream even when every vertex is white. `order` receives the
// vertices as the streams hold them.
Bytes meshBlob(std::vector<Vertex> vertices, bool colors, std::vector<Vertex>* order = nullptr);
std::vector<Vertex> meshVertices(const Bytes& blob);

struct BakeLight {
    std::array<float, 3> position, color; // colour already times intensity
    float range;
};
struct BakeSettings {
    P2eEnvironment environment;
    std::vector<BakeLight> lights;
    float tiling = 0;  // world units per texture repeat; 0 keeps the UVs
    float maxEdge = 2; // longer edges are split so vertex light and fog stay smooth
};
// Splits large triangles and writes lit vertex colours. Positions stay in object space.
std::vector<Vertex> bake(const std::vector<Vertex>& vertices, const P2eMat4& world, const BakeSettings& settings);

Bytes collisionBlob(const std::vector<Triangle>& triangles);

// What importing a .gltf or .glb also needs: files it refers to, and its base
// colour image if it has exactly one.
struct GltfImage {
    Bytes bytes;
    std::string extension; // ".png" or ".jpg"
};
std::vector<std::filesystem::path> gltfBuffers(const std::filesystem::path& file); // relative to the file
std::optional<GltfImage> gltfBaseColor(const std::filesystem::path& file);

} // namespace p2e
