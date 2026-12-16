// glTF parsing shared by the mesh and skin importers. Host only.
#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include <cgltf.h>

namespace p2e {

struct GltfFree {
    void operator()(cgltf_data* d) const { cgltf_free(d); }
};
using Gltf = std::unique_ptr<cgltf_data, GltfFree>;

// `bytes` must outlive the result: a .glb is read in place.
Gltf parseGltf(const std::filesystem::path& file, const std::string& bytes);
// Loads and validates the buffers; refuses references outside the file's folder.
bool loadBuffers(const std::filesystem::path& file, cgltf_data* data);

} // namespace p2e
