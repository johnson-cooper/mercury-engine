// Editor-side project and scene documents (JSON on disk). Host only.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "p2e/format.h"

namespace p2e {

using Id = std::uint64_t;
using Color = std::array<std::uint8_t, 4>;

constexpr Id kBuiltinCube = 1;
constexpr Id kBuiltinChecker = 2;
constexpr Id kBuiltinBadge = 3;
constexpr Id kBuiltinFont = 4;
constexpr Id kBuiltinQuad = 5; // 1 by 1 in the XY plane, facing +Z: decals
// Not an asset of the project: the cooker's own mesh for a scene's sky.
constexpr Id kBuiltinSkySphere = 6;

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
// Unlit shows the texture as is; Lit is shaded by the sun and ambient light at run
// time; Baked computes ambient, sun and point lights into the vertices when cooking.
enum class Lighting { Unlit, Lit, Baked };
enum class Blend { Opaque, Cutout, Alpha, Additive };
struct MeshRenderer {
    Id mesh = kBuiltinCube;
    Id texture = kBuiltinChecker;
    Color color{255, 255, 255, 255};
    Lighting lighting = Lighting::Unlit;
    Blend blend = Blend::Opaque;
    bool doubleSided = false, fog = true;
    float tiling = 0; // baked only: world units per texture repeat, 0 keeps the mesh UVs
    // Coarser meshes used from a distance on (ascending; mesh 0 ends the list),
    // with the same texture. Beyond cullDistance, if not 0, nothing is drawn.
    struct Level {
        Id mesh = 0;
        float distance = 0;
    };
    std::array<Level, P2E_LOD_LEVELS> lods{};
    float cullDistance = 0;
};
struct PointLight { // contributes to Baked meshes only
    Color color{255, 255, 255, 255};
    float intensity = 1, range = 6;
};
struct FpsPlayer {
    float radius = 0.3f, height = 1.7f, eyeHeight = 1.5f, stepHeight = 0.35f;
    float moveSpeed = 4, turnSpeed = 2.4f, jumpSpeed = 4.5f, gravity = 12, maxFall = 20;
    Id jumpSound = 0, hurtSound = 0;
};
// What stops a first-person player. Without `box` it is the mesh's triangles; a
// collider that moves is always a box.
struct Collider {
    bool box = false;
    std::array<float, 3> center{0, 0, 0}, half{0.5f, 0.5f, 0.5f};
};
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
enum class TriggerKind { Collect = 1, Hazard = 2, Goal = 3, Switch = 4, Script = 5 };
struct Trigger {
    TriggerKind kind = TriggerKind::Collect;
    std::array<float, 2> halfSize{12, 12};
    std::string scene; // Goal: scene to load; empty restarts this one
    Id sound = 0;
    float halfDepth = 0.5f; // 3D only
    Id target = 0;          // Switch: the entity whose triggered mover starts
    bool use = false;       // fires only when the player presses square inside it
    bool needsAll = false;  // ignored until every collectible is taken
};
struct Mover {
    std::array<float, 3> offset{96, 0, 0};
    float period = 2;
    bool triggered = false; // waits for a switch, moves once and stays
};
struct Text {
    std::string text = "Text";
    float size = 16;
    Color color{255, 255, 255, 255};
    int layer = 100;
    bool world = false; // otherwise it stays put on screen
    Id font = 0;
    float wrapWidth = 0;
    int alignment = 0;
    bool multiline = false; // paragraph mode: multi-line, word wrap and alignment
};
struct CameraFollow {};

// Attaches a behaviour from the project's scripts/ (p2e/game.h). At most one of
// target, scene and sound is set: it becomes the script's `ref`.
struct Script {
    std::string behaviour;
    std::array<float, 4> params{0, 0, 0, 0};
    Id target = 0;     // an entity of this scene
    std::string scene; // a scene path
    Id sound = 0;
};
// Keyframes relative to the authored transform: offset added, rotation (degrees)
// applied after it, scale multiplied.
struct Keyframe {
    float time = 0; // seconds; the first key is at 0
    std::array<float, 3> offset{0, 0, 0};
    std::array<float, 3> rotation{0, 0, 0};
    std::array<float, 3> scale{1, 1, 1};
};
// Sent to the entity's scripts when the playing clip passes `time`.
struct SkinEvent {
    std::string clip; // by its name in the file; empty is the first
    float time = 0;   // seconds
    std::string name; // the event's name, at most 31 bytes
};
// Plays the clips of a skinned glTF mesh (the entity's mesh renderer).
struct Skin {
    std::string clip; // by its name in the file; empty is the first
    bool autoplay = true, loop = true;
    float speed = 1;
    bool rootMotion = false; // the root joint's horizontal movement goes to scripts
    std::vector<SkinEvent> events;
};
// A world sector (C20): the entity and everything below it, whose meshes and
// textures are in memory only near the camera. The box is world aligned around
// the entity; the margin keeps it loaded a little further out.
struct Sector {
    std::array<float, 3> half{8, 4, 8}; // metres
    float margin = 4;
};
// A particle emitter (C21): squares facing the camera, born at the entity
// within `spread` degrees of its up direction. Lengths are metres, or canvas
// pixels on a 2D entity; `gravity` pulls down.
struct ParticleEmitter {
    Id texture = 0;                              // none is plain white
    int maximum = 64;                            // living particles, 1..256
    float rate = 20;                             // births per second; 0: only bursts
    int burst = 0;                               // born at once when it starts
    float lifetime = 1, lifetimeVariation = 0.2f; // seconds
    float speed = 1, speedVariation = 0.2f;
    float spread = 20;                           // degrees from up, 0..180
    float gravity = 0;                           // downward acceleration
    float startSize = 0.2f, endSize = 0.2f;      // side of the square
    Color startColor{255, 255, 255, 255}, endColor{255, 255, 255, 0};
    bool additive = false; // otherwise alpha blending
    bool emitting = true;  // at the start
};
// The defaults for an entity on the canvas, in pixels.
ParticleEmitter canvasEmitter();
// Who drives a vehicle, as P2E_DRIVER_*.
enum class Driver { Pad = 0, Computer = 1, Script = 2 };
// An arcade vehicle (C22): the entity's mesh and children are its body, facing
// -Z. Metres and seconds; steering in degrees a second.
struct Vehicle {
    Driver driver = Driver::Pad;
    float topSpeed = 30, reverseSpeed = 8;
    float acceleration = 12, braking = 30, drag = 4;
    float steering = 120;        // degrees a second
    float steeringAtSpeed = 0.5f; // the share of it left at top speed
    float grip = 8, handbrakeGrip = 1.5f;
    float radius = 0.9f;
    float rideHeight = 0.5f; // of the entity above the ground
    float skill = 0.8f;      // of the computer driver
};
// A point of the lap; number 0 is the start and finish line.
struct TrackPoint {
    int number = 0;
    float halfWidth = 6;
    bool checkpoint = false;
};
// A camera that follows `target` from behind.
struct ChaseCamera {
    Id target = 0;
    float distance = 6, height = 2.5f, stiffness = 6;
};
struct KeyframeAnimation {
    bool loop = true, autoplay = true;
    std::vector<Keyframe> keys;
};

struct Entity {
    Id id = 0;
    Id parent = 0; // 0 = root
    Id folder = 0; // 0 = root; editor-only Hierarchy folder when parent == 0
    std::string name;
    bool enabled = true;
    bool saved = false;
    std::uint32_t savedStateVersion = 0; // zero opts out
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
    std::optional<PointLight> light;
    std::optional<FpsPlayer> fpsPlayer;
    std::optional<Collider> collider;
    std::optional<Script> script;
    std::optional<KeyframeAnimation> keyframes;
    std::optional<Skin> skin;
    std::optional<Sector> sector;
    std::optional<ParticleEmitter> particles;
    std::optional<Vehicle> vehicle;
    std::optional<TrackPoint> trackPoint;
    std::optional<ChaseCamera> chaseCamera;
    std::string joint; // of the parent's skin: the entity is attached to it
    std::string tag;    // scripts find and spawn entities by tag
    std::string prefab; // on the root of a prefab instance: its file
    bool prefabPart = false; // below such a root, and replaced when it is updated

    // 2D entities live on the canvas: they use transform2d, not transform3d.
    bool is2D() const;
};

// Light and fog of the 3D view. Colours: 255 is 1.0.
struct Environment {
    Color ambient{255, 255, 255, 255};
    std::array<float, 3> sunDirection{0.4f, 1.0f, 0.3f}; // towards the sun
    Color sunColor{0, 0, 0, 255};
    Color fogColor{0, 0, 0, 255};
    float fogStart = 0, fogEnd = 0; // no fog unless end > start
};

// The panorama around the camera in 3D: its width once around, its height from
// straight up to straight down. No texture is no sky: the clear colour.
struct Sky {
    Id texture = 0;
    Color tint{255, 255, 255, 255}; // alpha is not used
};

struct SceneFolder {
    Id id = 0;
    Id parent = 0; // 0 = root
    std::string name = "Folder";
};

struct Scene {
    Environment environment;
    std::string name = "Main";
    Color clearColor{24, 28, 48, 255};
    Id music = 0;
    std::vector<SceneFolder> folders;
    std::vector<Entity> entities;
    float fade = 0; // seconds to fade in from and out to black
    // Cook a navigation grid from the static collision (first-person scenes).
    bool navigation = false;
    // How many sectors are in memory at once, 1..P2E_MAX_SECTOR_SLOTS.
    int residentSectors = P2E_DEFAULT_SECTOR_SLOTS;
    Sky sky;
    int laps = 3; // of a race, where the scene has track points
    bool showHud = true; // whether the project's global HUD scene is drawn over this scene

    Entity* find(Id id);
    const Entity* find(Id id) const;
    SceneFolder* findFolder(Id id);
    const SceneFolder* findFolder(Id id) const;
};

enum class AssetType { Mesh, Texture, Sound, Font };

// How a texture is cooked. Auto picks the smallest format that keeps every
// colour; an indexed format reduces the colours when there are too many.
enum class TextureFormat { Rgba32, Auto, Indexed8, Indexed4 };

struct Asset {
    Id id = 0;
    AssetType type = AssetType::Texture;
    std::string name;
    std::filesystem::path path; // relative to the project root; empty for built-ins
    TextureFormat format = TextureFormat::Rgba32; // textures only, kept in the .meta sidecar
    bool loops = false; // sounds only: the Loops setting, kept in the .meta sidecar
};

// Targets the budget tools compare a project against. The memory sizes are real
// capacities and may only be lowered; the rest are guidelines a project chooses,
// not hardware limits.
struct BudgetProfile {
    std::string name = "balanced3d"; // "2d", "balanced3d", "large3d" or "custom"
    int targetFps = 60;
    int sceneTriangles = 15000; // visible at a scene's start
    int meshTriangles = 4000;   // one mesh
    int textureBinds = 48;      // texture switches in a frame
    int transparentMeshes = 24;
    float overdraw = 4;         // 2D layers per screen
    int textureKiB = P2E_GS_TEXTURE_BYTES / 1024, soundKiB = P2E_SPU_SAMPLE_BYTES / 1024, pakKiB = P2E_MAX_PAK_BYTES / 1024;
    int eeReserveKiB = 2048; // EE memory to leave unused
};
// A preset by name; "custom" and unknown names give the balanced values.
BudgetProfile budgetPreset(const std::string& name);

// 2: every project has an explicit save-data id. 3: it lists its features.
constexpr int kProjectVersion = 3;

// Optional engine modules a project uses (docs/INTERFACE_CONTRACTS.md). The
// shared core is always present, and only modules that exist are listed.
enum Feature : unsigned {
    kFeature2D = 1 << 0,
    kFeature3D = 1 << 1,
    kFeatureAudio = 1 << 2,
    kFeatureMusicStream = 1 << 3,
    kFeatureSave = 1 << 4,
    kFeatureMmce = 1 << 5,
    kFeatureSkinning = 1 << 6, // the bit of P2E_MODULE_SKINNING
    kFeatureSectors = 1 << 7,  // the bit of P2E_MODULE_SECTORS
    kFeatureParticles = 1 << 8, // the bit of P2E_MODULE_PARTICLES
    kFeatureVehicles = 1 << 9,  // the bit of P2E_MODULE_VEHICLES
    kFeatureNetwork = 1 << 10,  // a platform capability, like saving: no PAK content needs it
};
struct FeatureInfo {
    Feature bit;
    const char* name;  // in the project file
    const char* title; // shown to people
    const char* help;
    unsigned needs;    // features this one cannot work without
};
inline constexpr FeatureInfo kFeatures[] = {
    {kFeature2D, "2d", "2D", "Tilemaps, sprites, text (also on top of 3D) and the 2D player", 0},
    {kFeature3D, "3d", "3D", "Meshes, lights, 3D collision and the first-person player", 0},
    {kFeatureAudio, "audio", "Audio", "Sound effects and music held in sound memory", 0},
    {kFeatureMusicStream, "music-stream", "Streamed music", "Long music read from storage while playing", kFeatureAudio},
    {kFeatureSave, "save", "Saving", "Memory card saves", 0},
    {kFeatureMmce, "mmce", "MMCE boot", "Starting the game from an MMCE device", 0},
    {kFeatureSkinning, "skinning", "Skeletal animation", "Skinned glTF characters and their clips, skinned on the CPU", kFeature3D},
    {kFeatureSectors, "sectors", "World sectors", "Parts of a 3D scene whose meshes and textures are loaded near the camera", kFeature3D},
    {kFeatureParticles, "particles", "Particles", "Particle emitters, in 3D and on the canvas", 0},
    {kFeatureVehicles, "vehicles", "Vehicles", "Arcade cars, tracks with laps and a camera that follows them", kFeature3D},
    {kFeatureNetwork, "network", "Network",
     "The game is a client of a dedicated server, over the Ethernet adapter: the first-person arena's or a two-player 2D game's",
     0},
};
inline constexpr unsigned kAllFeatures = kFeature2D | kFeature3D | kFeatureAudio | kFeatureMusicStream | kFeatureSave | kFeatureMmce |
                                         kFeatureSkinning | kFeatureSectors | kFeatureParticles | kFeatureVehicles |
                                         kFeatureNetwork;
// What a new project, or one from before features, has: networking costs memory
// most games do not need, so it is chosen.
inline constexpr unsigned kDefaultFeatures = kAllFeatures & ~static_cast<unsigned>(kFeatureNetwork);
// The set with everything its members need added.
unsigned resolveFeatures(unsigned features);
// The set after turning one feature on or off, keeping it consistent.
unsigned withFeature(unsigned features, Feature feature, bool on);

struct BatchImportResult {
    std::vector<Id> imported;
    std::vector<std::string> skipped;
};

struct Project {
    int formatVersion = kProjectVersion; // of the file it was loaded from
    BudgetProfile budget;
    unsigned features = kDefaultFeatures; // older formats have every feature of their time
    std::filesystem::path root;
    std::string name = "Untitled";
    std::string gameId; // stable; names the game's save data. Older projects use the name.
    std::string startupScene = "scenes/main.p2scene";
    std::string hudScene; // optional global HUD scene rendered across scenes
    std::vector<Asset> assets; // built-ins first, then assets/ with .meta sidecars

    const Asset* findAsset(Id id) const;
    const Asset* findAssetByName(const std::string& name) const;
    void scanAssets();
    // Copies a source file into assets/ (or a subfolder of it) and gives it an ID. Throws on failure.
    Id importAsset(const std::filesystem::path& source, const std::string& targetFolder = "assets");
    // Recursively imports supported assets from `folder`, preserving subfolder layout under `targetFolder`.
    BatchImportResult importAssetFolder(const std::filesystem::path& folder, const std::string& targetFolder = "assets");
    // Asset folder paths relative to the root (`assets/...`), with forward slashes, sorted.
    std::vector<std::string> assetFolders() const;
    std::string createAssetFolder(const std::string& parentFolder, const std::string& name);
    void moveAsset(Id id, const std::string& targetFolder);
    void deleteEmptyAssetFolder(const std::string& folder);
    // Changes how an imported texture is cooked. Throws for built-ins and other types.
    void setTextureFormat(Id id, TextureFormat format);
    // Whether an imported sound repeats when a script loops it. Throws likewise.
    void setSoundLoops(Id id, bool loops);
    // Scene paths and folders relative to the root, with forward slashes, sorted.
    std::vector<std::string> sceneFiles() const;
    std::vector<std::string> sceneFolders() const;
    std::string createSceneFolder(const std::string& parentFolder, const std::string& name);
    std::string moveScene(const std::string& fromPath, const std::string& targetFolder);
    void deleteEmptySceneFolder(const std::string& folder);
};

Id newId();
std::string idToString(Id id);
Id idFromString(const std::string& text);

// All of these throw std::runtime_error with a readable message. Scene paths
// are relative to the project root and must stay inside it.
std::string sceneToJson(const Scene& scene);
// Throws when scene JSON holds a number that could not be loaded again.
void requireNumbers(const std::string& sceneJson);
Scene sceneFromJson(const std::string& text);
void saveScene(const Project& project, const Scene& scene, const std::string& path = {});
Scene loadScene(const Project& project, const std::string& path = {});
void saveProject(const Project& project);
Project loadProject(const std::filesystem::path& projectFile);
// Rewrites an older project file in the current format, after copying it to
// project.p2proj.v<N>.bak. Returns what was done, or an empty string.
std::string migrateProject(Project& project);
// Creates a folder with project.p2proj and a starter scene (camera, cube, sprite).
Project createProject(const std::filesystem::path& folder, const std::string& name);
// A playable two-level 2D platformer with generated art and sound.
Project createPlatformerProject(const std::filesystem::path& folder, const std::string& name);
// A playable first-person level with generated art and sound.
// The authored ID of its second player, off in single player: a server and its
// clients name it.
inline constexpr Id kArenaGuestId = 0xa11e4a0000000002ull;
inline constexpr Id kArenaThirdId = 0xa11e4a0000000003ull;
inline constexpr Id kArenaFourthId = 0xa11e4a0000000004ull;
Project createArenaProject(const std::filesystem::path& folder, const std::string& name);
// The Quiet Bell: a small role-playing game with a village, a dungeon and two sets of combat rules.
// Its second player's body, off in single player: a server and its clients name it.
inline constexpr Id kRpgPartnerId = 0x52b0000000000002ull;
Project createRpgProject(const std::filesystem::path& folder, const std::string& name);
Project createFirstPersonProject(const std::filesystem::path& folder, const std::string& name);
// Sunspur Circuit: a three-lap race against three computer drivers.
Project createRacingProject(const std::filesystem::path& folder, const std::string& name);
// Makes the road, walls, track points, scenery and grid of a racing project's
// startup scene again from its data/track.txt. Only what is below the entity
// "Track (generated)" is replaced; the cars and the menu camera are moved.
void rebuildRacingTrack(const std::filesystem::path& projectFile);
// Still scenes that each stress one part of the runtime, for measuring.
Project createBenchmarkProject(const std::filesystem::path& folder, const std::string& name);
Scene starterScene();
// The gameplay sample: Lantern Keeper, with its scripts and prefabs.
Project createGameplayProject(const std::filesystem::path& folder, const std::string& name);

// Prefabs (prefab.cpp). A prefab is an entity and its children in the scene
// format; instances are ordinary entities.
Scene extractPrefab(const Scene& scene, Id root);
// Returns the new root. `path` is remembered for later updates.
Id instantiatePrefab(Scene& scene, const Scene& prefab, const std::string& path, Id parent);
// Replaces every instance of `path`, keeping each one's name, placement and
// script settings. Returns how many there were.
int updateInstances(Scene& scene, const Scene& prefab, const std::string& path);
// Writes prefabs/<name>.p2prefab and returns that path.
std::string savePrefab(const Project& project, const Scene& scene, Id root, const std::string& name);
Scene loadPrefab(const Project& project, const std::string& path);
std::vector<std::string> prefabFiles(const Project& project);

void writeFileAtomic(const std::filesystem::path& file, const std::string& bytes);
std::string readFile(const std::filesystem::path& file);

} // namespace p2e
