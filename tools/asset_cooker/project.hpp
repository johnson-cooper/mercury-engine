// Editor-side project and scene documents (JSON on disk). Host only.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace p2e {

using Id = std::uint64_t;
using Color = std::array<std::uint8_t, 4>;

constexpr Id kBuiltinCube = 1;
constexpr Id kBuiltinChecker = 2;
constexpr Id kBuiltinBadge = 3;

struct Transform3D {
    std::array<float, 3> position{0, 0, 0};
    std::array<float, 3> rotation{0, 0, 0}; // degrees, applied X then Y then Z
    std::array<float, 3> scale{1, 1, 1};
};
struct Transform2D {
    std::array<float, 2> position{0, 0};
    float rotation = 0; // degrees, clockwise on screen
    std::array<float, 2> scale{1, 1};
};
struct Camera { float fovY = 60, nearZ = 0.1f, farZ = 100; };
struct MeshRenderer { Id mesh = kBuiltinCube; Id texture = kBuiltinChecker; Color color{255, 255, 255, 255}; };
struct SpriteRenderer { Id texture = kBuiltinBadge; std::array<float, 2> size{64, 64}; Color color{255, 255, 255, 255}; int layer = 0; };
struct Spin { std::array<float, 3> degreesPerSecond{0, 45, 0}; };

struct Entity {
    Id id = 0;
    Id parent = 0; // 0 = root
    std::string name;
    bool enabled = true;
    std::optional<Transform3D> transform3d;
    std::optional<Transform2D> transform2d;
    std::optional<Camera> camera;
    std::optional<MeshRenderer> mesh;
    std::optional<SpriteRenderer> sprite;
    std::optional<Spin> spin;
};

struct Scene {
    std::string name = "Main";
    Color clearColor{24, 28, 48, 255};
    std::vector<Entity> entities;

    Entity* find(Id id);
    const Entity* find(Id id) const;
};

enum class AssetType { Mesh, Texture };

struct Asset {
    Id id = 0;
    AssetType type = AssetType::Texture;
    std::string name;
    std::filesystem::path path; // relative to the project root; empty for built-ins
};

struct Project {
    std::filesystem::path root;
    std::string name = "Untitled";
    std::string startupScene = "scenes/main.p2scene";
    std::vector<Asset> assets; // built-ins first, then assets/ with .meta sidecars

    const Asset* findAsset(Id id) const;
    void scanAssets();
    // Copies a source file into assets/ and gives it an ID. Throws on failure.
    Id importAsset(const std::filesystem::path& source);
};

Id newId();
std::string idToString(Id id);
Id idFromString(const std::string& text);

// All of these throw std::runtime_error with a readable message.
std::string sceneToJson(const Scene& scene);
Scene sceneFromJson(const std::string& text);
void saveScene(const Project& project, const Scene& scene);
Scene loadScene(const Project& project);
void saveProject(const Project& project);
Project loadProject(const std::filesystem::path& projectFile);
// Creates a folder with project.p2proj and a starter scene (camera, cube, sprite).
Project createProject(const std::filesystem::path& folder, const std::string& name);
Scene starterScene();

void writeFileAtomic(const std::filesystem::path& file, const std::string& bytes);
std::string readFile(const std::filesystem::path& file);

} // namespace p2e
