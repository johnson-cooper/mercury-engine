// Editor state shared by the panels.
#pragma once

#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

#include "budget.hpp"
#include "build.hpp"
#include "cook.hpp"
#include "document.hpp"
#include "extensions.hpp"
#include "jobs.hpp"
#include "layout.hpp"
#include "level_inspection.hpp"
#include "mesh.hpp"
#include "net_playtest.hpp"
#include "play.hpp"
#include "renderer.hpp"
#include "replication_inspection.hpp"
#include "scripts.hpp"
#include "setup.hpp"
#include "telemetry.hpp"

namespace p2e {

// The cooked scene running in the portable runtime, exactly as the PS2 would load it.
class Preview {
public:
    // Recooks from the document. Keeps the previous state and returns the error text on failure.
    std::string rebuild(const Document& doc, CookCache& cache);
    // Fast in-place transform sync for live viewport/inspector dragging (no recook).
    bool syncTransform(const Scene& scene, Id id);
    bool syncTransforms(const Scene& scene, const std::vector<Id>& ids);
    // Restarts from another scene of the cooked PAK.
    bool load(std::uint32_t entry);
    void reset() { valid_ = false; }
    std::uint64_t pakRevision() const { return pakRevision_; }
    const P2eWorld* world() const { return valid_ ? &world_ : nullptr; }
    P2eWorld* mutableWorld() { return valid_ ? &world_ : nullptr; }
    const P2ePak* pak() const { return valid_ ? &pak_ : nullptr; }
    const CookResult& cooked() const { return cooked_; }
    // The scripts' behaviours for worlds loaded from now on, and their variables.
    void bind(const P2eBehaviour* behaviours, std::uint32_t count) { behaviours_ = behaviours, behaviourCount_ = count; }
    P2eGame& game() { return game_; }

private:
    struct alignas(16) Block { unsigned char bytes[16]; };
    CookResult cooked_;
    std::unordered_map<Id, std::uint32_t> entityIndex_;
    std::vector<Block> data_, arena_;
    P2ePak pak_{};
    P2eWorld world_{};
    bool valid_ = false;
    std::uint64_t pakRevision_ = 0;
    const P2eBehaviour* behaviours_ = nullptr;
    std::uint32_t behaviourCount_ = 0;
    P2eGame game_{};
};

struct OrbitCamera {
    float yaw = 0.6f, pitch = -0.45f, distance = 6.0f;
    float target[3] = {0, 0, 0};
    P2eMat4 world() const;
};

// Scene view of 2D content: canvas position at the view's top-left, and screen
// pixels per canvas pixel. `fit` asks for a fresh framing.
struct FlatCamera {
    float pan[2] = {0, 0};
    float zoom = 1;
    bool fit = true;
};

enum class Tool { Select, Paint, Erase, Rect };

enum class DialogKind {
    NewProjectFolder,
    OpenProject,
    ImportAsset,
    ImportAssetFolder,
    Pcsx2,
    Report,
    ExportFolder,
    ExportIso,
    ExportServer
};

enum class ProjectTemplate { Empty, Platformer, FirstPerson, Benchmark, Gameplay, Arena, Rpg, Racing };

struct Editor {
    SDL_Window* window = nullptr;
    Document doc;
    bool open = false;
    Id selected = 0;
    std::set<Id> selectedEntities;
    Id selectionAnchor = 0;
    bool selectionLocked = false;
    std::vector<Id> lastViewportHits;
    Id selectedFolder = 0;
    std::set<Id> hiddenEntities;
    std::set<Id> hiddenFolders;
    bool showHudPreview = true;
    bool isEntityHidden(Id id) const;
    bool isFolderHidden(Id id) const;
    void selectSingle(Id id);
    void toggleSelect(Id id);
    void addSelect(Id id);
    void selectRange(const std::vector<Id>& visibleOrder, Id clicked);
    void clearEntitySelection();
    bool isSelected(Id id) const;
    std::vector<Id> selectionList() const;
    std::vector<Id> topLevelSelection() const;
    void pruneSelection();
    std::string selectedAssetFolder = "assets";
    std::string selectedSceneFolder = "scenes";
    std::set<Id> selectedAssets;
    Id assetSelectionAnchor = 0;
    void selectSingleAsset(Id id);
    void toggleSelectAsset(Id id);
    void selectAssetRange(const std::vector<Id>& visibleOrder, Id clicked);
    bool isAssetSelected(Id id) const;
    std::set<std::string> selectedScenes;
    std::string sceneSelectionAnchor;
    void selectSingleScene(const std::string& path);
    void toggleSelectScene(const std::string& path);
    void selectSceneRange(const std::vector<std::string>& visibleOrder, const std::string& clicked);
    bool isSceneSelected(const std::string& path) const;
    bool focusScenes = false;
    std::vector<std::string> cachedAssetFolders;
    std::vector<std::string> cachedSceneFiles;
    std::vector<std::string> cachedSceneFolders;
    std::uint64_t cachedBrowserRevision = 0;
    void refreshBrowserCaches(bool force = false);

    GlRenderer renderer;
    Preview preview;
    CookCache cache;
    // What a mesh asset's file offers the Skin component, read when it changes.
    struct SkinInfo {
        std::filesystem::file_time_type written{};
        bool skinned = false;
        std::vector<std::string> clips;
        std::size_t jointCount = 0;
        std::vector<std::uint32_t> frames;
        std::vector<MaterialSource> materials;
        std::string materialProblem;
        std::vector<float> lengths;      // of each clip, seconds
        std::vector<std::string> joints; // what a child entity can be attached to
        std::string problem;
    };
    std::map<Id, SkinInfo> skins;
    const SkinInfo& skinInfo(Id mesh);
    std::vector<Diagnostic> modelWarnings;
    void updateModelWarnings();
    struct ClipPreview {
        Id entity = 0;
        std::uint32_t clip = 0;
        float time = 0;
        bool active = false, playing = false;
    } clipPreview;
    void inspectModel(Id mesh, const Entity* entity);
    bool renderClipPreview(float dt, P2eWorld& view, P2eSkinState* states, std::uint8_t* skinOf);
    // Whether a model's materials use several images, so that a renderer without
    // a texture draws an atlas of them. Read once; forgotten on reimport.
    std::map<Id, bool> severalTextures;
    bool hasSeveralTextures(Id mesh);
    // Sets the entity's mesh, adding or removing its Skin component to match.
    void assignMesh(Entity& entity, Id mesh);
    std::uint64_t cookedRevision = 0;
    bool pendingRecook = false;
    bool pendingBudget = false;
    // Fast-path transform update during live dragging; falls back to full recook on release.
    void touchTransform(Id id);
    void touchTransforms(const std::vector<Id>& ids);
    OrbitCamera camera;
    FlatCamera flat;
    bool view2D = false;
    bool gameView = false;
    bool nativeResolution = true;
    bool playing = false;
    float accumulator = 0;
    int gizmo = 0; // 0 move, 1 rotate, 2 scale
    bool snapEnabled = false;
    float snapMove3D = 0.5f;   // metres
    float snapRotate = 15.0f;  // degrees
    float snapScale = 0.25f;   // scale step
    float snapMove2D = 16.0f;  // canvas pixels

    Tool tool = Tool::Select;
    std::uint16_t brush = 1; // tile painted by Paint and Rect
    bool showCollision = true;
    bool showCookedLevel = false;
    std::string levelCookProblem;
    LevelInspection levelInspection;
    bool levelProbe = false;
    unsigned levelPicks = 0;
    std::array<std::array<float, 3>, 2> levelPoints{};
    LevelPath levelPath;
    void levelTools();
    void pickLevelPoint(const float origin[3], const float direction[3]);
    bool showVolumes = true; // 3D: colliders, triggers, lights and the player

    PlayDevices play;
    ScriptLibrary scripts;
    bool playPending = false; // waiting for the scripts to compile

    // Budget window: calculated from the last cook, measured from the running game.
    std::optional<BudgetReport> budget;
    std::optional<ElfFootprint> elf; // of the last export
    std::filesystem::file_time_type elfWritten{};
    Capture capture;
    std::string captureSource; // empty: nothing to show
    LogTail tail;
    std::string budgetTab; // a tab to bring forward once
    Id selectedAsset = 0;
    bool scrollToAsset = false;
    unsigned launchesSeen = 0, pollCountdown = 0;

    std::vector<std::string> console;
    std::vector<std::filesystem::path> recent;
    std::filesystem::path prefDir;
    std::ofstream logFile; // prefDir/editor.log
    unsigned logo = 0;     // texture, 0 if the image is missing
    bool showAbout = false, showShortcuts = false, showExtensions = false;
    std::vector<Extension> extensions;
    Jobs jobs; // extension programs, one at a time
    // "Set up your tools": what was found when last looked, and the installs asked for.
    struct Tool_ {
        DependencyStatus status;
        InstallPlan plan;
    };
    std::vector<Tool_> tools;
    Jobs installs; // apart from jobs: opening a project must not end an install
    std::vector<std::string> installTail;
    bool showSetup = false, focusSetup = false, setupAtStartup = true;
    // Starts editor.log, keeping the previous run's, and says if that run did not end.
    void startLog();
    void endLog(); // a clean exit

    // File dialog results arrive on another thread.
    std::mutex dialogMutex;
    std::vector<std::pair<DialogKind, std::string>> dialogResults;

    bool quit = false;
    std::function<void()> afterUnsaved; // waiting for Save / Discard / Cancel
    bool askRecover = false;
    bool showGameData = false, gameDataFocused = false; // focused: undo keys act on it
    std::string gameDataEditError, gameDataDraftPath, gameDataDraft;
    std::uint64_t gameDataRevision = 0; // what the preview was cooked from
    bool unsavedLeaves = false;         // the waiting action leaves the project
    bool askFeatures = false; // open the Project features window

    UiSettings ui;
    float scale = 1; // the display's content scale
    float viewRect[4] = {}; // where the viewport last drew its picture, in window coordinates
    std::optional<LayoutPreset> applyPreset;
    std::string applyLayoutName; // a saved layout, loaded before the next frame
    void setTheme(Theme theme);
    void saveUi();
    void storeLayout(const std::string& name);
    void removeLayout(const std::string& name);
    void beforeFrame(); // applies what may only change between frames

    void log(const std::string& line);
    void openProject(const std::filesystem::path& file);
    void newProject(const std::filesystem::path& folder, const std::string& name, ProjectTemplate kind);
    void openScene(const std::string& path);
    void newScene(const std::string& name, bool twoD, const std::string& folder = "scenes");
    // Runs `action` now, or after asking about unsaved changes. Game data stays
    // open across scenes, so it is only asked about when `leaving` the project.
    void guarded(std::function<void()> action, bool leaving = false);
    void save();
    void importAsset(const std::filesystem::path& file);
    void importAssetFolder(const std::filesystem::path& folder);
    void reimport(); // rescans assets/ and recooks
    void exportPak();
    void buildAndRun();
    // Asks for a destination, then builds and writes the game there.
    void exportDialog(bool iso);
    void exportGame(const std::filesystem::path& destination, bool iso);
    void exportServerDialog();
    void exportDedicatedServer(const std::filesystem::path& destination);
    NetPlaytest networkPlaytest;
    bool showNetworkPlaytest = false, focusNetworkPlaytest = false;
    char networkAddress[16] = {}; // optional IPv4 bind address for this session
    bool startNetworkPlaytest(int clients);
    void stopNetworkPlaytest();
    void networkPlaytestWindow();
    bool showReplication = false;
    bool focusReplication = false;
    std::uint64_t replicationRevision = 0;
    ProjectReplication replication;
    void replicationWindow();
    void setPlaying(bool play);
    // Adds an entity where the current view can see it, and selects it.
    void addEntity(NewEntity kind, Id parent, Id folder = 0);
    BuildManager build;
    std::filesystem::path pcsx2Setting() const;
    void requestQuit();
    void loadRecent();
    // Takes the user to what a warning is about.
    void reveal(const std::string& scene, Id entity, Id asset);
    void setTextureFormat(Id asset, TextureFormat format);
    void setSoundLoops(Id asset, bool loops);
    void saveTargets();
    void openReport(const std::filesystem::path& file);
    void openReportDialog();

    void frame(float dt); // builds the whole UI

private:
    std::filesystem::path networkPlaytestDirectory;
    std::string networkPlaytestError;
    void sceneChanged();
    void followGame();
};

void viewMenu(Editor& editor, bool& askLayoutName);
void addMenu(Editor& editor, Id parent, Id folder = 0);
void hierarchyPanel(Editor& editor);
void assetsPanel(Editor& editor);
void scenesPanel(Editor& editor);
void attempt(Editor& editor, const std::function<void()>& action);
void openAssetImportDialog(Editor& editor);
void openAssetFolderImportDialog(Editor& editor);
void duplicateSelectedEntity(Editor& editor);
void deleteSelectedEntity(Editor& editor);
void openSetup(Editor& editor);
void offerSetup(Editor& editor); // at startup: opens it if something needed is missing
// True, with the setup window opened, when the tool is not there.
bool needTool(Editor& editor, Dependency which);
void pollInstalls(Editor& editor);
void setupWindow(Editor& editor);
void reloadExtensions(Editor& editor);
void extensionsMenu(Editor& editor);
void extensionsWindow(Editor& editor);
// True when an enabled extension imports this kind of file; its program is queued.
bool importWithExtension(Editor& editor, const std::filesystem::path& file);
void runExportHooks(Editor& editor, const std::filesystem::path& destination);
void helpMenu(Editor& editor);
void helpWindows(Editor& editor);
void loadLogo(Editor& editor); // after the GL context exists
void drawLogo(const Editor& editor, float size);
void layoutNamePopup(Editor& editor, bool open);
void mainToolbar(Editor& editor);
void statusBar(Editor& editor);
void drawViewport(Editor& editor, float dt);
void drawBudget(Editor& editor);
void drawInspector(Editor& editor);
// `optional` offers "None" for meshes too.
bool assetCombo(Editor& editor, const char* label, AssetType type, Id& value, bool optional = false,
                const char* none = nullptr); // what choosing no asset is called

void gameDataWindow(Editor& editor);

} // namespace p2e
