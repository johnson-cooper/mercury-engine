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
constexpr Id kBuiltinFont = 4;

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
struct SpriteRenderer {
    Id texture = kBuiltinBadge;
    std::array<float, 2> size{64, 64};
    Color color{255, 255, 255, 255};
    int layer = 0;
    bool screen = false; // HUD: ignores the 2D camera
};
struct Spin { std::array<float, 3> degreesPerSecond{0, 45, 0}; };

// A grid painted from a tileset image; the entity position is its top-left corner.
struct Tilemap {
    Id tileset = kBuiltinChecker;
    std::array<int, 2> tileSize{32, 32}; // canvas pixels
    int columns = 4, rows = 4;           // tiles in the tileset image
    int width = 20, height = 14;         // cells
    std::vector<std::uint16_t> cells;    // row major, 0 = empty; may be shorter than width*height
    std::vector<std::uint8_t> flags;     // P2E_TILE_* for tile 1, 2, ...
    Color color{255, 255, 255, 255};
    int layer = -10;

    std::uint16_t cell(int x, int y) const;
    void setCell(int x, int y, std::uint16_t tile);
    void resize(int newWidth, int newHeight); // keeps what still fits
};
// Frames of a sprite sheet. Clips are {first frame, frame count}: idle, run, jump, fall.
struct SpriteAnimation {
    int columns = 4, rows = 1;
    float fps = 8;
    std::array<std::array<int, 2>, 4> clips{{{0, 4}, {0, 0}, {0, 0}, {0, 0}}};
};
struct Player {
    std::array<float, 2> halfSize{12, 15};
    float moveSpeed = 200, jumpSpeed = 520, gravity = 1300, maxFall = 640;
    bool topDown = false;
    Id jumpSound = 0, hurtSound = 0;
};
enum class TriggerKind { Collect = 1, Hazard = 2, Goal = 3 };
struct Trigger {
    TriggerKind kind = TriggerKind::Collect;
    std::array<float, 2> halfSize{12, 12};
    std::string scene; // Goal: scene to load; empty restarts this one
    Id sound = 0;
};
struct Mover {
    std::array<float, 2> offset{96, 0};
    float period = 2;
};
struct Text {
    std::string text = "Text";
    float size = 16;
    Color color{255, 255, 255, 255};
    int layer = 100;
    bool world = false; // otherwise it stays put on screen
};
struct CameraFollow {};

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
    std::optional<Tilemap> tilemap;
    std::optional<SpriteAnimation> animation;
    std::optional<Player> player;
    std::optional<Trigger> trigger;
    std::optional<Mover> mover;
    std::optional<Text> text;
    std::optional<CameraFollow> cameraFollow;

    // 2D entities live on the canvas: they use transform2d, not transform3d.
    bool is2D() const;
};

struct Scene {
    std::string name = "Main";
    Color clearColor{24, 28, 48, 255};
    Id music = 0;
    std::vector<Entity> entities;

    Entity* find(Id id);
    const Entity* find(Id id) const;
};

enum class AssetType { Mesh, Texture, Sound };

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
    const Asset* findAssetByName(const std::string& name) const;
    void scanAssets();
    // Copies a source file into assets/ and gives it an ID. Throws on failure.
    Id importAsset(const std::filesystem::path& source);
    // Scene paths relative to the root, with forward slashes, sorted.
    std::vector<std::string> sceneFiles() const;
};

Id newId();
std::string idToString(Id id);
Id idFromString(const std::string& text);

// All of these throw std::runtime_error with a readable message. Scene paths
// are relative to the project root and must stay inside it.
std::string sceneToJson(const Scene& scene);
Scene sceneFromJson(const std::string& text);
void saveScene(const Project& project, const Scene& scene, const std::string& path = {});
Scene loadScene(const Project& project, const std::string& path = {});
void saveProject(const Project& project);
Project loadProject(const std::filesystem::path& projectFile);
// Creates a folder with project.p2proj and a starter scene (camera, cube, sprite).
Project createProject(const std::filesystem::path& folder, const std::string& name);
// A playable two-level 2D platformer with generated art and sound.
Project createPlatformerProject(const std::filesystem::path& folder, const std::string& name);
Scene starterScene();

void writeFileAtomic(const std::filesystem::path& file, const std::string& bytes);
std::string readFile(const std::filesystem::path& file);

} // namespace p2e
