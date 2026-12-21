// Editor document operations: hierarchy, undo/redo, save and autosave recovery.
#include <map>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

#include "package.hpp"
#include "cook.hpp"
#include "document.hpp"
#include "extensions.hpp"
#include "p2e/runtime.h"
#include "p2e/game.h"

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

static std::uint32_t little32(const std::string& bytes, std::size_t at)
{
    std::uint32_t v = 0;
    for (int i = 3; i >= 0; i--) v = v << 8 | static_cast<unsigned char>(bytes.at(at + i));
    return v;
}

// What a console or PC sees in an image: the root directory's files by name.
static std::map<std::string, std::string> readIso(const std::string& image)
{
    std::map<std::string, std::string> files;
    constexpr std::size_t sector = 2048, descriptor = 16 * sector;
    if (image.size() < 21 * sector || image.size() % sector || image.compare(descriptor + 1, 5, "CD001")) return files;
    if (little32(image, descriptor + 80) * sector != image.size()) return files;
    const std::size_t root = little32(image, descriptor + 156 + 2) * sector;
    for (std::size_t at = root; at < root + sector && image[at]; at += static_cast<unsigned char>(image[at])) {
        const std::string name = image.substr(at + 33, static_cast<unsigned char>(image[at + 32]));
        if (name.size() > 1) files[name] = image.substr(little32(image, at + 2) * sector, little32(image, at + 10));
    }
    return files;
}

static void packaging(const fs::path& dir)
{
    fs::create_directories(dir);
    const std::string elf(5000, 'e'), pak(2048, 'p');
    p2e::writeFileAtomic(dir / "built.elf", elf);
    p2e::writeFileAtomic(dir / "cooked.pak", pak);
    p2e::writeFileAtomic(dir / "sdk.txt", "the license\n");
    const p2e::GamePackage game{dir / "built.elf", dir / "cooked.pak", "My Game", {{"PS2SDK", dir / "sdk.txt"}}};

    p2e::exportFolder(game, dir / "folder");
    CHECK(p2e::readFile(dir / "folder" / "GAME.ELF") == elf && p2e::readFile(dir / "folder" / "GAME.PAK") == pak);
    CHECK(p2e::readFile(dir / "folder" / "README.TXT").starts_with("My Game\r\n"));
    CHECK(p2e::readFile(dir / "folder" / "LICENSES.TXT").find("the license") != std::string::npos);
    CHECK(p2e::readFile(dir / "folder" / "LICENSES.TXT").find("Mozilla Public License") != std::string::npos);

    p2e::exportIso(game, dir / "game.iso");
    auto files = readIso(p2e::readFile(dir / "game.iso"));
    CHECK(files.size() == 5);
    CHECK(files["GAME.ELF;1"] == elf && files["GAME.PAK;1"] == pak);
    CHECK(files["SYSTEM.CNF;1"].starts_with("BOOT2 = cdrom0:\\GAME.ELF;1\r\n"));
    CHECK(!fs::exists(dir / "game.iso.partial"));
    const std::string first = p2e::readFile(dir / "game.iso");
    p2e::exportIso(game, dir / "game.iso");
    CHECK(p2e::readFile(dir / "game.iso") == first); // the same input gives the same image

    // Without the network feature there is no settings file and no lwIP notice.
    CHECK(!files.count("NETWORK.CFG;1") && !fs::exists(dir / "folder" / "NETWORK.CFG"));
    CHECK(files["LICENSES.TXT;1"].find("lwIP") == std::string::npos);

    // With it: the template, which a later export leaves as the player made it.
    p2e::GamePackage online = game;
    online.network = true;
    p2e::exportFolder(online, dir / "online");
    CHECK(p2e::readFile(dir / "online" / "NETWORK.CFG") == p2e::networkTemplate());
    CHECK(p2e::readFile(dir / "online" / "README.TXT").find("NETWORK.CFG") != std::string::npos);
    CHECK(p2e::readFile(dir / "online" / "LICENSES.TXT").find("Swedish Institute") != std::string::npos);
    p2e::writeFileAtomic(dir / "online" / "NETWORK.CFG", "server=10.0.0.2\n");
    p2e::exportFolder(online, dir / "online");
    CHECK(p2e::readFile(dir / "online" / "NETWORK.CFG") == "server=10.0.0.2\n");
    p2e::exportIso(online, dir / "online.iso");
    files = readIso(p2e::readFile(dir / "online.iso"));
    CHECK(files.size() == 6 && files["NETWORK.CFG;1"] == p2e::networkTemplate());
    // The project's own file replaces both.
    p2e::writeFileAtomic(dir / "network.cfg", "server=10.0.0.3\n");
    online.networkFile = dir / "network.cfg";
    p2e::exportFolder(online, dir / "online");
    CHECK(p2e::readFile(dir / "online" / "NETWORK.CFG") == "server=10.0.0.3\n");
    p2e::exportIso(online, dir / "online.iso");
    files = readIso(p2e::readFile(dir / "online.iso"));
    CHECK(files["NETWORK.CFG;1"] == "server=10.0.0.3\n");

    bool refused = false;
    try {
        p2e::exportIso({dir / "none.elf", dir / "cooked.pak", "x", {}}, dir / "none.iso");
    } catch (const std::exception&) {
        refused = true;
    }
    CHECK(refused && !fs::exists(dir / "none.iso"));

    // Dual stripped + unstripped ELF export (folder + ISO 9660 8.3).
    const std::string debugElf(9000, 'd');
    p2e::writeFileAtomic(dir / "built.unstripped.elf", debugElf);
    p2e::GamePackage dual = game;
    dual.unstrippedElf = dir / "built.unstripped.elf";
    p2e::exportFolder(dual, dir / "dual");
    CHECK(p2e::readFile(dir / "dual" / "GAME.ELF") == elf);
    CHECK(p2e::readFile(dir / "dual" / "GAME_UNSTRIPPED.ELF") == debugElf);
    CHECK(p2e::readFile(dir / "dual" / "README.TXT").find("GAME_UNSTRIPPED.ELF") != std::string::npos);

    p2e::exportIso(dual, dir / "dual.iso");
    files = readIso(p2e::readFile(dir / "dual.iso"));
    CHECK(files.size() == 6);
    CHECK(files["GAME.ELF;1"] == elf && files["GAME_DBG.ELF;1"] == debugElf);
    CHECK(files["SYSTEM.CNF;1"].starts_with("BOOT2 = cdrom0:\\GAME.ELF;1\r\n"));
    CHECK(files["README.TXT;1"].find("GAME_DBG.ELF") != std::string::npos);

    // Missing unstrippedElf is rejected cleanly.
    p2e::GamePackage badDual = game;
    badDual.unstrippedElf = dir / "missing.unstripped.elf";
    bool refusedDual = false;
    try {
        p2e::exportIso(badDual, dir / "bad-dual.iso");
    } catch (const std::exception&) {
        refusedDual = true;
    }
    CHECK(refusedDual && !fs::exists(dir / "bad-dual.iso"));

    // findEeStrip locates toolchain/ee/bin/mips64r5900el-ps2-elf-strip[.exe] from a ps2build root.
    const fs::path fakePs2 = dir / "fake-ps2build";
#ifdef _WIN32
    const fs::path fakeStrip = fakePs2 / "toolchain" / "ee" / "bin" / "mips64r5900el-ps2-elf-strip.exe";
    const fs::path fakeTool = fakePs2 / "ps2build.exe";
#else
    const fs::path fakeStrip = fakePs2 / "toolchain" / "ee" / "bin" / "mips64r5900el-ps2-elf-strip";
    const fs::path fakeTool = fakePs2 / "ps2build";
#endif
    fs::create_directories(fakeStrip.parent_path());
    p2e::writeFileAtomic(fakeStrip, "strip");
    p2e::writeFileAtomic(fakeTool, "ps2build");
    CHECK(p2e::findEeStrip(fakeTool) == fakeStrip);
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

// Animation events, root motion and a joint are saved, undone with the rest,
// and survive a prefab update; a new parent has other joints.
static void animationFields(const fs::path& dir)
{
    p2e::createProject(dir, "Animation");
    p2e::Document d;
    d.open(dir / "project.p2proj");
    const p2e::Id hero = d.add(p2e::NewEntity::Empty, 0);
    const p2e::Id sword = d.add(p2e::NewEntity::Empty, hero);
    d.scene.find(hero)->skin.emplace();
    d.touch();
    d.commit();

    d.scene.find(hero)->skin->events.push_back({"walk", 0.25f, "step"});
    d.scene.find(hero)->skin->rootMotion = true;
    d.touch();
    d.commit();
    d.scene.find(sword)->joint = "handR";
    d.touch();
    d.undo();
    CHECK(d.scene.find(sword)->joint.empty() && d.scene.find(hero)->skin->events.size() == 1);
    d.undo();
    CHECK(d.scene.find(hero)->skin->events.empty() && !d.scene.find(hero)->skin->rootMotion);
    d.redo();
    d.redo();
    CHECK(d.scene.find(sword)->joint == "handR" && d.scene.find(hero)->skin->rootMotion);

    d.save();
    d.open(dir / "project.p2proj");
    {
        const p2e::Entity* h = d.scene.find(hero);
        CHECK(h->skin->rootMotion && h->skin->events.size() == 1 && h->skin->events[0].clip == "walk" &&
              h->skin->events[0].time == 0.25f && h->skin->events[0].name == "step");
        CHECK(d.scene.find(sword)->joint == "handR");
    }

    CHECK(d.reparent(sword, hero) && d.scene.find(sword)->joint == "handR"); // the same parent
    d.makePrefab(sword, "sword");
    CHECK(d.scene.find(sword)->joint == "handR");
    const p2e::Id spare = d.addPrefab("prefabs/sword.p2prefab", hero);
    CHECK(d.scene.find(spare)->joint.empty()); // placement is the instance's own
    d.updateFromPrefab("prefabs/sword.p2prefab");
    CHECK(d.scene.find(sword)->joint == "handR" && d.scene.find(spare)->joint.empty());
    const p2e::Id other = d.add(p2e::NewEntity::Empty, 0);
    CHECK(d.reparent(sword, other) && d.scene.find(sword)->joint.empty());
    d.undo();
    CHECK(d.scene.find(sword)->joint == "handR" && d.scene.find(sword)->parent == hero);
}

// The Sector component and the resident-sectors setting are undone and saved.
static void sectorFields(const fs::path& dir)
{
    p2e::createProject(dir, "Sectors");
    p2e::Document d;
    d.open(dir / "project.p2proj");
    const p2e::Id wing = d.add(p2e::NewEntity::Empty, 0);
    d.scene.find(wing)->sector = p2e::Sector{{3, 4, 5}, 6};
    d.touch();
    d.commit();
    d.scene.residentSectors = 3;
    d.touch();
    d.commit();
    d.undo();
    CHECK(d.scene.residentSectors == 2 && d.scene.find(wing)->sector);
    d.undo();
    CHECK(!d.scene.find(wing)->sector);
    d.redo();
    d.redo();
    d.save();
    d.open(dir / "project.p2proj");
    const p2e::Entity* e = d.scene.find(wing);
    CHECK(d.scene.residentSectors == 3 && e->sector && e->sector->half[2] == 5 && e->sector->margin == 6);
}

// The Particle emitter component is added, undone, redone and saved.
static void particleFields(const fs::path& dir)
{
    p2e::createProject(dir, "Particles");
    p2e::Document d;
    d.open(dir / "project.p2proj");
    const p2e::Id smoke = d.add(p2e::NewEntity::Empty, 0);
    d.scene.find(smoke)->particles.emplace();
    d.touch();
    d.commit();
    d.scene.find(smoke)->particles->maximum = 200;
    d.scene.find(smoke)->particles->additive = true;
    d.scene.find(smoke)->particles->endColor = {10, 20, 30, 40};
    d.touch();
    d.commit();
    d.undo();
    CHECK(d.scene.find(smoke)->particles->maximum == 64 && !d.scene.find(smoke)->particles->additive);
    d.undo();
    CHECK(!d.scene.find(smoke)->particles);
    d.redo();
    d.redo();
    d.save();
    d.open(dir / "project.p2proj");
    const p2e::Entity* e = d.scene.find(smoke);
    CHECK(e->particles && e->particles->maximum == 200 && e->particles->additive && e->particles->emitting &&
          e->particles->endColor[1] == 20 && e->particles->endColor[3] == 40);
}

// The Vehicle, Track point and Chase camera components and the Laps setting are
// added, undone, redone and saved, and a copy's camera follows the copy.
static void vehicleFields(const fs::path& dir)
{
    p2e::createProject(dir, "Vehicles");
    p2e::Document d;
    d.open(dir / "project.p2proj");
    CHECK(d.scene.laps == 3);
    const p2e::Id group = d.add(p2e::NewEntity::Empty, 0);
    const p2e::Id car = d.add(p2e::NewEntity::Empty, group);
    const p2e::Id eye = d.add(p2e::NewEntity::Empty, group);
    d.commit();
    d.scene.find(car)->vehicle.emplace();
    d.scene.find(car)->trackPoint.emplace();
    d.scene.find(eye)->chaseCamera = p2e::ChaseCamera{car, 6, 2.5f, 6};
    d.touch();
    d.commit();
    d.scene.find(car)->vehicle->driver = p2e::Driver::Computer;
    d.scene.find(car)->vehicle->topSpeed = 44;
    d.scene.find(car)->trackPoint->checkpoint = true;
    d.scene.find(eye)->chaseCamera->distance = 9;
    d.scene.laps = 5;
    d.touch();
    d.commit();
    d.undo();
    CHECK(d.scene.laps == 3 && d.scene.find(car)->vehicle->topSpeed == 30 && d.scene.find(eye)->chaseCamera->distance == 6);
    CHECK(d.scene.find(car)->vehicle->driver == p2e::Driver::Pad && !d.scene.find(car)->trackPoint->checkpoint);
    d.undo();
    CHECK(!d.scene.find(car)->vehicle && !d.scene.find(car)->trackPoint && !d.scene.find(eye)->chaseCamera);
    d.redo();
    d.redo();
    d.save();
    d.open(dir / "project.p2proj");
    const p2e::Entity* c = d.scene.find(car);
    const p2e::Entity* e = d.scene.find(eye);
    CHECK(d.scene.laps == 5 && c->vehicle && c->vehicle->driver == p2e::Driver::Computer && c->vehicle->topSpeed == 44);
    CHECK(c->trackPoint && c->trackPoint->checkpoint && e->chaseCamera && e->chaseCamera->distance == 9 &&
          e->chaseCamera->target == car);

    const p2e::Id copy = d.duplicate(group);
    int followers = 0;
    for (const auto& each : d.scene.entities)
        if (each.chaseCamera && each.id != eye) {
            followers++;
            const p2e::Entity* target = d.scene.find(each.chaseCamera->target);
            CHECK(target && target->id != car && target->parent == copy && target->vehicle);
        }
    CHECK(followers == 1);

    // A prefab instance's camera follows the instance's own car.
    const std::string prefab = p2e::savePrefab(d.project, d.scene, group, "rig");
    const p2e::Id instance = p2e::instantiatePrefab(d.scene, p2e::loadPrefab(d.project, prefab), prefab, 0);
    bool own = false;
    for (const auto& each : d.scene.entities)
        if (each.parent == instance && each.chaseCamera) {
            const p2e::Entity* target = d.scene.find(each.chaseCamera->target);
            own = target && target->parent == instance;
        }
    CHECK(own);

    // A scene saved before vehicles reads as it did: no components, three laps.
    const std::string plain = p2e::sceneToJson(p2e::Scene{});
    CHECK(plain.find("laps") == std::string::npos && p2e::sceneFromJson(plain).laps == 3);
}

// The scene's Sky setting is undone and saved.
static void skySetting(const fs::path& dir)
{
    p2e::createProject(dir, "Sky");
    p2e::Document d;
    d.open(dir / "project.p2proj");
    d.scene.sky = {p2e::kBuiltinChecker, {1, 2, 3, 255}};
    d.touch();
    d.commit();
    d.undo();
    CHECK(d.scene.sky.texture == 0 && d.scene.sky.tint[0] == 255);
    d.redo();
    d.save();
    d.open(dir / "project.p2proj");
    CHECK(d.scene.sky.texture == p2e::kBuiltinChecker && d.scene.sky.tint[2] == 3);
}

// A format 1 project is upgraded on open, once, keeping the old file.
static void migration(const fs::path& dir)
{
    p2e::createProject(dir, "Old Game");
    const std::string old = "{\"format\":\"p2proj\",\"version\":1,\"name\":\"Old Game\",\"startupScene\":\"scenes/main.p2scene\"}";
    std::ofstream(dir / "project.p2proj", std::ios::binary | std::ios::trunc) << old;

    p2e::Document d;
    d.open(dir / "project.p2proj");
    CHECK(!d.notice.empty() && d.project.formatVersion == p2e::kProjectVersion);
    CHECK(d.project.gameId == "Old Game"); // what format 1 named the saves after
    std::ifstream backup(dir / "project.p2proj.v1.bak", std::ios::binary);
    CHECK(std::string(std::istreambuf_iterator<char>(backup), {}) == old);
    const p2e::Project loaded = p2e::loadProject(dir / "project.p2proj");
    CHECK(loaded.formatVersion == p2e::kProjectVersion && loaded.gameId == "Old Game" && loaded.name == "Old Game");
    CHECK(loaded.features == p2e::kDefaultFeatures); // nothing is taken from an old project, and no network added

    d.open(dir / "project.p2proj");
    CHECK(d.notice.empty());

    std::ofstream(dir / "project.p2proj", std::ios::binary | std::ios::trunc)
        << "{\"format\":\"p2proj\",\"version\":99,\"name\":\"Later\"}";
    std::string said;
    try {
        d.open(dir / "project.p2proj");
    } catch (const std::exception& error) {
        said = error.what();
    }
    CHECK(said.find("newer Mercury Engine") != std::string::npos);
    CHECK(d.project.name == "Old Game"); // the open document is left alone
}

// Extensions are read without running anything, and approval lasts exactly as
// long as their files stay the same.
static void extensions(const fs::path& dir)
{
    CHECK(p2e::sha256("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(p2e::sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(p2e::sha256(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

    const auto write = [](const fs::path& file, const std::string& text) {
        fs::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
    };
    const fs::path project = dir / "project", settings = dir / "settings";
    const fs::path good = project / "extensions" / "good";
    write(good / "extension.json",
          R"({"api":1,"name":"Good","version":"2","commands":[{"title":"Count","run":["tool","{scene}","a b"]}],)"
          R"("importers":[{"extensions":[".PPM"],"produces":".tga","run":["tool","{input}","{output}"]}],)"
          R"("afterExport":[["tool","{output}"]]})");
    write(good / "script.py", "print()");
    write(project / "extensions" / "future" / "extension.json", R"({"api":2,"name":"Future"})");
    write(project / "extensions" / "broken" / "extension.json", "{");
    write(settings / "extensions" / "native" / "extension.json",
          R"({"api":1,"name":"Native","importers":[{"extensions":[".png"],"produces":".tga","run":["tool"]}]})");
    fs::create_directories(project / "extensions" / "not-one");

    auto found = p2e::findExtensions(project, settings);
    CHECK(found.size() == 4);
    const auto named = [&](const std::string& name) -> p2e::Extension& {
        for (auto& x : found)
            if (x.name == name) return x;
        static p2e::Extension none;
        CHECK(false);
        return none;
    };
    CHECK(named("broken").problem.size() && named("future").problem.find("newer") != std::string::npos);
    CHECK(named("Native").problem.find("by the engine") != std::string::npos);
    p2e::Extension& x = named("Good");
    CHECK(x.problem.empty() && !x.enabled && x.version == "2" && x.commands.size() == 1 && x.afterExport.size() == 1);
    CHECK(x.importers.size() == 1 && x.importers[0].extensions[0] == ".ppm");

    p2e::enableExtension(x, settings, true);
    bool refused = false;
    try {
        p2e::enableExtension(named("broken"), settings, true);
    } catch (const std::exception&) {
        refused = true;
    }
    CHECK(refused);
    const auto enabled = [&] {
        for (const auto& e : p2e::findExtensions(project, settings))
            if (e.name == "Good") return e.enabled;
        return false;
    };
    CHECK(enabled() && p2e::unchanged(x));
    write(good / "script.py", "print('changed')");
    CHECK(!p2e::unchanged(x) && !enabled());
    write(good / "script.py", "print()");
    CHECK(enabled());
    write(good / "extra.py", "");
    CHECK(!enabled());

    const std::map<std::string, std::string> values{{"scene", "C:/a dir/{output}"}, {"output", "x"}};
    const auto args = p2e::expandCommand(x.commands[0].run, values);
    CHECK(args.size() == 3 && args[1] == "C:/a dir/{output}" && args[2] == "a b"); // values are not expanded again
    CHECK(p2e::expandCommand({"t", "{unknown} {scene"}, values)[1] == "{unknown} {scene");
    for (const char* program : {"run.bat", "RUN.CMD", "x.bat.", "x.cmd "}) {
        bool stopped = false;
        try {
            p2e::expandCommand({program}, values);
        } catch (const std::exception&) {
            stopped = true;
        }
        CHECK(stopped);
    }
}

static void gameDataOperations(p2e::Document& document)
{
    auto& data = document.gameData;
    constexpr const char* dialogue = R"({"id":"0000000000000001","name":"guide","nodes":[{"speaker":"Guide","text":"First","choices":[{"text":"Go","next":1}]},{"speaker":"Guide","text":"Last"}]})";
    data.append("/dialogues", dialogue);
    CHECK(data.dirty() && data.canUndo() && data.diagnostic().empty());
    const auto initial = data.source();
    data.move("/dialogues/0/nodes", 1, 0);
    CHECK(data.source().find("Last") < data.source().find("First"));
    CHECK(data.source().find("\"next\": 0") != std::string::npos);
    data.remove("/dialogues/0/nodes", 0);
    CHECK(data.source().find("\"next\": null") != std::string::npos);
    data.undo();
    data.undo();
    CHECK(data.source() == initial);
    data.redo();
    CHECK(data.source() != initial && data.diagnostic().empty());
    data.replace("/dialogues/0/name", "\"bad name\"");
    CHECK(data.diagnostic().find("dialogues[0]") != std::string::npos);
    data.undo();
    data.append("/dialogues/0/nodes/0/choices", R"({"text":"No","next":null})");
    data.append("/dialogues/0/nodes/0/choices", R"({"text":"Yes","next":1})");
    data.move("/dialogues/0/nodes/0/choices", 1, 0);
    data.remove("/dialogues/0/nodes/0/choices", 1);
    data.append("/items", R"({"id":2,"name":"item","title":"Item","description":"","max_count":1,"slot":"none"})");
    data.append("/quests", R"({"id":3,"name":"quest","title":"Quest","stages":["Look around"]})");
    CHECK(data.diagnostic().empty());
    data.save();
    p2e::GameDataDocument reopened;
    reopened.open(document.project.root);
    CHECK(!reopened.dirty() && data.source() == reopened.source());

    // Unfinished data is kept: it saves, and the complaint names the record.
    const std::uint64_t revision = data.revision();
    const std::string complete = data.source();
    data.append("/dialogues/0/nodes/0/effects", R"({"kind":"give","target":999,"value":1})");
    CHECK(data.revision() != revision && data.diagnostic().find("nodes[0]: effects[0]:") != std::string::npos);
    CHECK(document.dirty() && !document.sceneDirty());
    document.autosave(); // game data alone leaves no scene autosave behind
    CHECK(!document.hasAutosave());
    data.discard();
    CHECK(!data.dirty() && !data.canUndo() && data.source() == complete && data.diagnostic().empty());
    data.append("/dialogues/0/nodes/0/effects", R"({"kind":"give","target":999,"value":1})");
    data.save();
    reopened.open(document.project.root);
    CHECK(reopened.source() == data.source() && !reopened.diagnostic().empty());
    data.undo();
    CHECK(data.dirty() && data.source() == complete);
    data.save();

    // Moving a node later keeps the links on the same records.
    data.append("/dialogues/0/nodes", R"({"speaker":"","text":"Third","next":0})");
    data.replace("/dialogues/0/nodes/0/next", "1");
    data.move("/dialogues/0/nodes", 0, 2);
    CHECK(data.diagnostic().empty() && data.source().find("\"next\": 2") != std::string::npos &&
          data.source().find("\"next\": 0") != std::string::npos);
    data.undo();
    data.undo();
    data.undo();
    CHECK(!data.dirty() && data.source() == complete);
}

static void organization(const fs::path& dir)
{
    p2e::createProject(dir, "Organization");
    p2e::Document d;
    d.open(dir / "project.p2proj");

    // Hierarchy folders, grouping, undo/redo and persistence.
    const p2e::Id rootFolder = d.addFolder(0, "World");
    const p2e::Id subFolder = d.addFolder(rootFolder, "Props");
    CHECK(d.scene.folders.size() == 2 && d.scene.findFolder(subFolder)->parent == rootFolder);
    CHECK(!d.reparentFolder(rootFolder, subFolder)); // cycle refused
    CHECK(!d.reparentFolder(rootFolder, rootFolder));

    const p2e::Id cube = d.add(p2e::NewEntity::Cube, 0, subFolder);
    CHECK(d.scene.find(cube)->folder == subFolder && d.scene.find(cube)->parent == 0);
    CHECK(d.renameFolder(subFolder, "StaticProps") && d.scene.findFolder(subFolder)->name == "StaticProps");

    const p2e::Id emptyGroup = d.groupInEmpty(cube);
    CHECK(emptyGroup != 0 && d.scene.find(emptyGroup)->folder == subFolder);
    CHECK(d.scene.find(cube)->parent == emptyGroup && d.scene.find(cube)->folder == 0);
    d.undo();
    CHECK(!d.scene.find(emptyGroup) && d.scene.find(cube)->parent == 0 && d.scene.find(cube)->folder == subFolder);
    d.redo();
    CHECK(d.scene.find(cube)->parent == emptyGroup);

    // Deleting a folder while keeping entities moves root entities up to its parent folder.
    d.removeFolder(subFolder, false);
    CHECK(!d.scene.findFolder(subFolder) && d.scene.find(emptyGroup)->folder == rootFolder);
    d.undo();
    CHECK(d.scene.findFolder(subFolder) && d.scene.find(emptyGroup)->folder == subFolder);

    // Deleting a folder and contents removes both the folder and its entities.
    d.removeFolder(rootFolder, true);
    CHECK(d.scene.folders.empty() && !d.scene.find(emptyGroup) && !d.scene.find(cube));
    d.undo();
    CHECK(d.scene.folders.size() == 2 && d.scene.find(cube));

    d.save();
    p2e::Document reopened;
    reopened.open(dir / "project.p2proj");
    CHECK(reopened.scene.folders.size() == 2 && reopened.scene.find(cube)->parent == emptyGroup);

    // Asset folders and moving assets while keeping their IDs.
    const std::string spriteDir = d.project.createAssetFolder("assets", "sprites");
    const std::string nestedDir = d.project.createAssetFolder(spriteDir, "ui");
    CHECK(d.project.assetFolders().size() == 2);

    std::string tga(18 + 8 * 8 * 4, '\xff');
    const unsigned char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 0, 8, 0, 32, 0x28};
    tga.replace(0, sizeof header, reinterpret_cast<const char*>(header), sizeof header);
    const fs::path src = dir / "icon.tga";
    p2e::writeFileAtomic(src, tga);
    const p2e::Id texId = d.project.importAsset(src, spriteDir);
    CHECK(d.project.findAsset(texId)->path.generic_string() == "assets/sprites/icon.tga");
    d.project.moveAsset(texId, nestedDir);
    CHECK(d.project.findAsset(texId)->path.generic_string() == "assets/sprites/ui/icon.tga");

    bool refusedNonEmpty = false;
    try {
        d.project.deleteEmptyAssetFolder(nestedDir);
    } catch (const std::exception&) {
        refusedNonEmpty = true;
    }
    CHECK(refusedNonEmpty);
    d.project.moveAsset(texId, "assets");
    d.project.deleteEmptyAssetFolder(nestedDir);
    d.project.deleteEmptyAssetFolder(spriteDir);
    CHECK(d.project.assetFolders().empty());

    // Scene folders, recursive discovery, moving scenes and updating links & startup.
    const std::string ch1 = d.project.createSceneFolder("scenes", "chapter1");
    const std::string bossPath = d.newSceneInFolder(ch1, "boss", false);
    CHECK(bossPath == "scenes/chapter1/boss.p2scene");
    const p2e::Id goal = d.add(p2e::NewEntity::Goal, 0);
    d.scene.find(goal)->trigger->scene = "scenes/main.p2scene";
    d.touch();
    d.save();

    const auto allScenes = d.project.sceneFiles();
    CHECK(allScenes.size() == 2 && allScenes[0] == "scenes/chapter1/boss.p2scene" && allScenes[1] == "scenes/main.p2scene");
    CHECK(d.project.sceneFolders().size() == 1 && d.project.sceneFolders()[0] == "scenes/chapter1");

    const std::string ch2 = d.project.createSceneFolder("scenes", "chapter2");
    const std::string movedMain = d.moveScene("scenes/main.p2scene", ch2);
    CHECK(movedMain == "scenes/chapter2/main.p2scene");
    CHECK(d.project.startupScene == movedMain);
    CHECK(d.scene.find(goal)->trigger->scene == movedMain);
    d.save();

    const p2e::CookResult cooked = p2e::cook(d.project, d.scene, nullptr, d.scenePath);
    CHECK(cooked.blockers.empty() && !cooked.pak.empty());

    d.project.moveScene(bossPath, ch2);
    d.project.deleteEmptySceneFolder(ch1);
    CHECK(d.project.sceneFolders().size() == 1 && d.project.sceneFolders()[0] == "scenes/chapter2");
}

static void globalHudAndBatchImport(const fs::path& dir)
{
    p2e::createProject(dir, "GlobalHud");
    p2e::Document d;
    d.open(dir / "project.p2proj");

    // Batch folder import: preserves subfolder structure and skips glTF companion textures.
    const fs::path batch = dir / "import_src";
    fs::create_directories(batch / "ui");
    fs::create_directories(batch / "models");
    std::string tga(18 + 8 * 8 * 4, '\xff');
    const unsigned char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 0, 8, 0, 32, 0x28};
    tga.replace(0, sizeof header, reinterpret_cast<const char*>(header), sizeof header);
    p2e::writeFileAtomic(batch / "ui" / "bar.tga", tga);
    p2e::writeFileAtomic(batch / "top.tga", tga);
    p2e::writeFileAtomic(batch / "ui" / "ignored.txt", "skip me");
    const float corners[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    p2e::writeFileAtomic(batch / "models" / "tri.bin", std::string(reinterpret_cast<const char*>(corners), sizeof corners));
    p2e::writeFileAtomic(batch / "models" / "albedo.tga", tga);
    p2e::writeFileAtomic(
        batch / "models" / "tri.gltf",
        R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],)"
        R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],)"
        R"("textures":[{"source":0}],"images":[{"uri":"albedo.tga"}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":36}],"buffers":[{"uri":"tri.bin","byteLength":36}]})");
    const p2e::BatchImportResult imported = d.project.importAssetFolder(batch, "assets");
    CHECK(imported.imported.size() == 3 && imported.skipped.empty());
    CHECK(d.project.findAssetByName("bar.tga") &&
          d.project.findAssetByName("bar.tga")->path.generic_string() == "assets/ui/bar.tga");
    CHECK(d.project.findAssetByName("top.tga") &&
          d.project.findAssetByName("top.tga")->path.generic_string() == "assets/top.tga");
    CHECK(d.project.findAssetByName("tri.gltf") &&
          d.project.findAssetByName("tri.gltf")->path.generic_string() == "assets/models/tri.gltf");
    CHECK(!d.project.findAssetByName("albedo.tga")); // companion image stayed un-duplicated

    const p2e::Id barTex = d.project.findAssetByName("bar.tga")->id;

    // Global HUD scene: authored once, cooked across scenes without entity duplication.
    d.newScene("level2", true);
    const p2e::Id l2Player = d.add(p2e::NewEntity::Player, 0);
    CHECK(l2Player != 0);
    d.save();

    const std::string hudPath = d.newHudScene("scenes", "hud");
    CHECK(hudPath == "scenes/hud.p2scene" && d.project.hudScene == hudPath);
    const p2e::Id hudSprite = d.add(p2e::NewEntity::Sprite, 0);
    d.scene.find(hudSprite)->sprite->texture = barTex;
    d.scene.find(hudSprite)->sprite->screen = false; // cooker promotes HUD items to screen space
    d.scene.find(hudSprite)->sprite->layer = 0;
    const p2e::Id hudText = d.add(p2e::NewEntity::Text, 0);
    d.scene.find(hudText)->text->text = "$v00";
    d.scene.find(hudText)->text->world = true;
    d.touch();
    d.save();

    // Self-cook of hud.p2scene must not double its entities.
    const p2e::CookResult selfCook = p2e::cook(d.project, d.scene, nullptr, d.scenePath);
    CHECK(selfCook.entities.size() == 2);

    // Main scene transitions to level2; both receive the global HUD.
    d.openScene("scenes/main.p2scene");
    const p2e::Id worldSprite = d.add(p2e::NewEntity::Sprite, 0);
    d.scene.find(worldSprite)->sprite->layer = 120;
    const p2e::Id goal = d.add(p2e::NewEntity::Goal, 0);
    d.scene.find(goal)->trigger->scene = "scenes/level2.p2scene";
    d.touch();
    d.save();

    // Neither scene file has HUD entities duplicated inside it.
    CHECK(p2e::loadScene(d.project, "scenes/main.p2scene").entities.size() == 5);
    CHECK(p2e::loadScene(d.project, "scenes/level2.p2scene").entities.size() == 1);

    const p2e::CookResult cooked = p2e::cook(d.project, d.scene, nullptr, d.scenePath);
    CHECK(cooked.blockers.empty() && cooked.scenes.size() == 2);
    CHECK(cooked.scenes[0].entities.size() == 7 && cooked.scenes[1].entities.size() == 3);

    struct alignas(16) Block { unsigned char bytes[16]; };
    std::vector<Block> pakBuf((cooked.pak.size() + 15) / 16);
    std::memcpy(pakBuf.data(), cooked.pak.data(), cooked.pak.size());
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, pakBuf.data(), cooked.pak.size()) == P2E_OK);
    std::vector<Block> arena(p2e_pak_world_memory(&pak) / 16 + 1);
    P2eWorld world{};
    CHECK(p2e_world_init(&world, &pak, cooked.scenes[0].entry, arena.data(), arena.size() * 16) == P2E_OK);
    CHECK(p2e_pak_entity_index(&pak, cooked.scenes[0].entry, hudSprite) != P2E_NONE);
    CHECK(p2e_pak_entity_index(&pak, cooked.scenes[1].entry, hudSprite) != P2E_NONE);
    const auto* s0 = reinterpret_cast<const P2eSprite*>(reinterpret_cast<const std::uint8_t*>(world.scene) +
                                                          world.scene->section[P2E_SEC_SPRITE].offset);
    bool foundScreenHud = false;
    for (std::uint32_t i = 0; i < world.scene->section[P2E_SEC_SPRITE].count; i++)
        if (s0[i].entity == p2e_pak_entity_index(&pak, cooked.scenes[0].entry, hudSprite))
            foundScreenHud = (s0[i].flags & P2E_SCREEN_SPACE) != 0;
    CHECK(foundScreenHud);
    CHECK(p2e_world_init(&world, &pak, cooked.scenes[1].entry, arena.data(), arena.size() * 16) == P2E_OK);
    CHECK(p2e_entity_count(&world) == 3);

    // Per-scene opt-out (e.g. title/menu scene): undoable and omits HUD from main only.
    d.scene.showHud = false;
    d.touch();
    d.commit();
    d.undo();
    CHECK(d.scene.showHud);
    d.redo();
    CHECK(!d.scene.showHud);
    d.save();
    const p2e::CookResult optedOut = p2e::cook(d.project, d.scene, nullptr, d.scenePath);
    CHECK(optedOut.scenes[0].entities.size() == 5 && optedOut.scenes[1].entities.size() == 3);

    // Moving the HUD scene into a subfolder updates project.hudScene.
    const std::string uiFolder = d.project.createSceneFolder("scenes", "ui");
    const std::string movedHud = d.moveScene(hudPath, uiFolder);
    CHECK(movedHud == "scenes/ui/hud.p2scene" && d.project.hudScene == movedHud);

    // Paragraph entity preset creates a multi-line wrapped Text entity.
    const p2e::Id paraId = d.add(p2e::NewEntity::Paragraph, 0);
    const p2e::Entity* para = d.scene.find(paraId);
    CHECK(para && para->text && para->text->multiline && para->text->wrapWidth == 320.0f &&
          para->text->text.find('\n') != std::string::npos);

    // Disallowed component (Camera) in HUD scene is cleanly refused.
    d.openScene(movedHud);
    d.add(p2e::NewEntity::Camera, 0);
    d.save();
    d.openScene("scenes/level2.p2scene");
    bool refusedCamera = false;
    try {
        (void)p2e::cook(d.project, d.scene, nullptr, d.scenePath);
    } catch (const std::exception&) {
        refusedCamera = true;
    }
    CHECK(refusedCamera);
}

static void multiSelectionBatchOps(const fs::path& dir)
{
    p2e::createProject(dir, "MultiSel");
    p2e::Document d;
    d.open(dir / "project.p2proj");

    const p2e::Id a = d.add(p2e::NewEntity::Cube, 0);
    const p2e::Id aChild = d.add(p2e::NewEntity::Cube, a);
    const p2e::Id b = d.add(p2e::NewEntity::Cube, 0);
    const p2e::Id c = d.add(p2e::NewEntity::Cube, 0);
    const std::size_t baseCount = d.scene.entities.size();

    // duplicateMany skips selected descendants (aChild) and creates all copies in ONE undo step.
    const auto copies = d.duplicateMany({a, aChild, b});
    CHECK(copies.size() == 2 && d.scene.entities.size() == baseCount + 3);
    d.undo();
    CHECK(d.scene.entities.size() == baseCount);
    d.redo();
    CHECK(d.scene.entities.size() == baseCount + 3);

    // moveEntitiesToFolder moves multiple entities in ONE undo step.
    const p2e::Id folder = d.addFolder(0, "Batch");
    CHECK(d.moveEntitiesToFolder({a, aChild, b}, folder));
    CHECK(d.scene.find(a)->folder == folder && d.scene.find(b)->folder == folder && d.scene.find(aChild)->parent == a);
    d.undo();
    CHECK(d.scene.find(a)->folder == 0 && d.scene.find(b)->folder == 0);

    // groupManyInEmpty groups multiple roots under one new Empty in ONE undo step.
    const p2e::Id grp = d.groupManyInEmpty({a, b});
    CHECK(grp != 0 && d.scene.find(a)->parent == grp && d.scene.find(b)->parent == grp);
    d.undo();
    CHECK(!d.scene.find(grp) && d.scene.find(a)->parent == 0 && d.scene.find(b)->parent == 0);

    // reparentMany reparents multiple entities in ONE undo step while ignoring cycles.
    CHECK(d.reparentMany({a, b}, c));
    CHECK(d.scene.find(a)->parent == c && d.scene.find(b)->parent == c);
    CHECK(!d.reparentMany({c}, aChild)); // cycle rejected
    d.undo();
    CHECK(d.scene.find(a)->parent == 0 && d.scene.find(b)->parent == 0);

    // removeMany removes multiple entities (and descendants) in ONE undo step.
    d.removeMany({a, b});
    CHECK(!d.scene.find(a) && !d.scene.find(aChild) && !d.scene.find(b) && d.scene.find(c));
    d.undo();
    CHECK(d.scene.find(a) && d.scene.find(aChild) && d.scene.find(b));
}

int main()
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-doc-" + p2e::idToString(p2e::newId()));
    p2e::createProject(dir, "Doc");
    p2e::Document d;
    d.open(dir / "project.p2proj");
    CHECK(!d.dirty() && !d.canUndo());
    gameDataOperations(d);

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
    packaging(dir);
    fs::remove_all(dir);
    gsBudget(dir);
    fs::remove_all(dir);
    scenes(dir);
    prefabs(dir / "prefabs");
    migration(dir / "migration");
    animationFields(dir / "animation");
    sectorFields(dir / "sectors");
    particleFields(dir / "particles");
    vehicleFields(dir / "vehicles");
    skySetting(dir / "sky");
    extensions(dir / "extensions-test");
    organization(dir / "organization");
    globalHudAndBatchImport(dir / "hud-batch");
    multiSelectionBatchOps(dir / "multi-sel");
    fs::remove_all(dir);
    std::printf(failures ? "%d check(s) failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
