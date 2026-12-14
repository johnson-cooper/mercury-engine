// Editor document operations: hierarchy, undo/redo, save and autosave recovery.
#include <cstdio>
#include <filesystem>
#include <string>

#include "cook.hpp"
#include "document.hpp"

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(x)                                                     \
    do {                                                             \
        if (!(x)) {                                                  \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
            failures++;                                              \
        }                                                            \
    } while (0)

// Textures that fit on the desktop but not in GS memory must block a PS2 build.
static void gsBudget(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Budget");
    p2e::Scene scene = p2e::loadScene(project);
    std::string tga(18 + 512 * 512 * 4, '\xff'); // uncompressed 32-bit, top-left origin
    const unsigned char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 32, 0x28};
    tga.replace(0, sizeof header, reinterpret_cast<const char*>(header), sizeof header);
    const auto source = dir / "big.tga";
    p2e::writeFileAtomic(source, tga);

    const auto useImport = [&](std::size_t entity) {
        const p2e::Id id = project.importAsset(source);
        scene.entities.at(entity).mesh.reset();
        scene.entities.at(entity).sprite = p2e::SpriteRenderer{};
        scene.entities.at(entity).sprite->texture = id;
        scene.entities.at(entity).transform2d = p2e::Transform2D{};
        scene.entities.at(entity).transform3d.reset();
    };
    useImport(1);
    p2e::CookResult r = p2e::cook(project, scene);
    CHECK(r.blockers.empty() && r.textureBytes == 1024 * 1024 + 8192); // 512x512 plus the 64x64 badge
    useImport(2);
    r = p2e::cook(project, scene);
    CHECK(r.textureBytes == 2 * 1024 * 1024 && r.blockers.size() == 1 && !r.pak.empty());
}

static void scenes(const fs::path& dir)
{
    p2e::createProject(dir, "Scenes");
    p2e::Document d;
    d.open(dir / "project.p2proj");
    CHECK(d.scenePath == "scenes/main.p2scene");
    d.add(p2e::NewEntity::Cube, 0);
    const std::size_t mainCount = d.scene.entities.size();
    d.save();

    d.newScene("level", true);
    CHECK(d.scenePath == "scenes/level.p2scene" && d.scene.entities.empty() && !d.dirty() && !d.canUndo());
    d.add(p2e::NewEntity::Player, 0);
    d.add(p2e::NewEntity::Tilemap, 0);
    d.add(p2e::NewEntity::Collectible, 0);
    d.add(p2e::NewEntity::Goal, 0);
    d.add(p2e::NewEntity::Text, 0);
    d.autosave(); // beside this scene, not the startup scene
    CHECK(fs::exists(dir / "scenes" / "level.p2scene.autosave") && !fs::exists(dir / "scenes" / "main.p2scene.autosave"));
    d.save();
    CHECK(!d.hasAutosave());
    const p2e::CookResult cooked = p2e::cook(d.project, d.scene, nullptr, d.scenePath);
    CHECK(cooked.blockers.empty() && !cooked.pak.empty());

    d.openScene("scenes/main.p2scene");
    CHECK(d.scene.entities.size() == mainCount);
    d.openScene("scenes/level.p2scene");
    CHECK(d.scene.entities.size() == 5);
    d.makeStartupScene();
    p2e::Document again;
    again.open(dir / "project.p2proj");
    CHECK(again.scenePath == "scenes/level.p2scene" && again.scene.entities.size() == 5);

    for (const char* bad : {"", "level", "../out", "a/b", "c:d", ".hidden"}) {
        bool refused = false;
        try {
            d.newScene(bad, true);
        } catch (const std::exception&) {
            refused = true;
        }
        CHECK(refused);
    }
    CHECK(d.scenePath == "scenes/level.p2scene" && d.scene.entities.size() == 5);
}

// Prefab and pool operations are single undo steps that keep references inside.
static void prefabs(const fs::path& dir)
{
    p2e::createProject(dir, "Prefabs");
    p2e::Document d;
    d.open(dir / "project.p2proj");
    d.newScene("yard", true);
    const p2e::Id coin = d.add(p2e::NewEntity::Collectible, 0);
    d.scene.find(coin)->name = "Coin";
    d.makePrefab(coin, "coin");
    CHECK(d.scene.find(coin)->prefab == "prefabs/coin.p2prefab");
    const p2e::Id other = d.addPrefab("prefabs/coin.p2prefab", 0);
    CHECK(d.scene.entities.size() == 2 && d.scene.find(other)->prefab == d.scene.find(coin)->prefab);

    d.scene.find(coin)->trigger->halfSize = {30, 30};
    d.touch();
    CHECK(d.applyToPrefab(coin) == 2 && d.scene.find(other)->trigger->halfSize[0] == 30);
    d.undo();
    CHECK(d.scene.find(other)->trigger->halfSize[0] != 30);

    d.makePool(other, 7);
    CHECK(d.scene.entities.size() == 9);
    int pooled = 0;
    for (const auto& e : d.scene.entities) pooled += !e.enabled && e.tag == "Coin" && !e.prefab.empty();
    CHECK(pooled == 8);
    CHECK(p2e::cook(d.project, d.scene, nullptr, d.scenePath).blockers.empty());
    d.undo();
    CHECK(d.scene.entities.size() == 2 && d.scene.find(other)->enabled);

    const p2e::Id gate = d.add(p2e::NewEntity::Sprite, 0);
    const p2e::Id lever = d.add(p2e::NewEntity::Collectible, gate);
    d.scene.find(lever)->trigger->target = gate;
    const p2e::Id copy = d.duplicate(gate);
    for (const auto& e : d.scene.entities)
        if (e.parent == copy) CHECK(e.trigger->target == copy);

    bool refused = false;
    try {
        d.applyToPrefab(gate); // not an instance
    } catch (const std::exception&) {
        refused = true;
    }
    CHECK(refused);
}

int main()
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-doc-" + p2e::idToString(p2e::newId()));
    p2e::createProject(dir, "Doc");
    p2e::Document d;
    d.open(dir / "project.p2proj");
    CHECK(!d.dirty() && !d.canUndo());

    const p2e::Id parent = d.add(p2e::NewEntity::Cube, 0);
    const p2e::Id child = d.add(p2e::NewEntity::Sprite, parent);
    CHECK(d.dirty() && d.scene.entities.size() == 5);
    CHECK(!d.reparent(parent, child)); // cycle
    CHECK(!d.reparent(parent, parent));

    const p2e::Id copy = d.duplicate(parent);
    CHECK(d.scene.entities.size() == 7 && d.scene.find(copy));
    d.remove(parent);
    CHECK(d.scene.entities.size() == 5 && !d.scene.find(child));
    d.undo();
    CHECK(d.scene.entities.size() == 7 && d.scene.find(child));
    d.redo();
    CHECK(d.scene.entities.size() == 5);

    d.scene.name = "Renamed";
    d.touch();
    d.undo(); // commits the pending edit, then reverts it
    CHECK(d.scene.name == "Main");

    d.redo();
    d.autosave();
    CHECK(d.hasAutosave());
    {
        p2e::Document other; // simulates a restart after a crash
        other.open(dir / "project.p2proj");
        CHECK(other.scene.name == "Main" && other.hasAutosave());
        other.recover();
        CHECK(other.scene.name == "Renamed" && other.dirty() && other.canUndo());
    }
    d.save();
    CHECK(!d.dirty() && !d.hasAutosave());
    d.open(dir / "project.p2proj");
    CHECK(d.scene.name == "Renamed" && d.scene.entities.size() == 5);

    fs::remove_all(dir);
    gsBudget(dir);
    fs::remove_all(dir);
    scenes(dir);
    prefabs(dir / "prefabs");
    fs::remove_all(dir);
    std::printf(failures ? "%d check(s) failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
