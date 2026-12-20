// Every component through JSON and back, compared field by field, and what
// happens today to data the engine does not know.
//
// The comparisons take every struct apart with a structured binding, so adding a
// field to the document model stops this file compiling until it is covered.
#include <limits>
#include <set>
#include <string>
#include <tuple>

#include <nlohmann/json.hpp>

#include "areas.hpp"
#include "harness.hpp"
#include "staging.hpp"

#define SAME(Type, ...)                                                                \
    static bool operator==(const Type& left, const Type& right)                        \
    {                                                                                  \
        const auto fields = [](const Type& v) {                                        \
            const auto& [__VA_ARGS__] = v;                                             \
            return std::tie(__VA_ARGS__);                                              \
        };                                                                             \
        return fields(left) == fields(right);                                          \
    }

namespace p2e {
SAME(Transform3D, a, b, c)
SAME(Transform2D, a, b, c)
SAME(Camera, a, b, c)
SAME(MeshRenderer::Level, a, b)
SAME(MeshRenderer, a, b, c, d, e, f, g, h, i, j)
SAME(PointLight, a, b, c)
SAME(FpsPlayer, a, b, c, d, e, f, g, h, i, j, k)
SAME(Collider, a, b, c)
SAME(SkinEvent, a, b, c)
SAME(Skin, a, b, c, d, e, f)
SAME(Sector, a, b)
SAME(ParticleEmitter, a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p)
SAME(SpriteRenderer, a, b, c, d, e)
SAME(Spin, a)
SAME(SpriteAnimation, a, b, c, d)
SAME(Player, a, b, c, d, e, f, g, h)
SAME(Trigger, a, b, c, d, e, f, g, h)
SAME(Mover, a, b, c)
SAME(Text, a, b, c, d, e, f, g, h, i)
SAME(Vehicle, a, b, c, d, e, f, g, h, i, j, k, l, m)
SAME(TrackPoint, a, b, c)
SAME(ChaseCamera, a, b, c, d)
static bool operator==(const CameraFollow&, const CameraFollow&) { return true; }
SAME(Script, a, b, c, d, e)
SAME(Keyframe, a, b, c, d)
SAME(KeyframeAnimation, a, b, c)
SAME(Environment, a, b, c, d, e, f)
SAME(BudgetProfile, a, b, c, d, e, f, g, h, i, j, k)
SAME(Asset, a, b, c, d, e, f)
SAME(SceneFolder, a, b, c)

// `cells` may be shorter than the map, so it is compared cell by cell.
static bool operator==(const Tilemap& left, const Tilemap& right)
{
    const auto& [tileset, tileSize, columns, rows, width, height, cells, flags, color, layer] = left;
    const auto& [tileset2, tileSize2, columns2, rows2, width2, height2, cells2, flags2, color2, layer2] = right;
    if (std::tie(tileset, tileSize, columns, rows, width, height, flags, color, layer) !=
        std::tie(tileset2, tileSize2, columns2, rows2, width2, height2, flags2, color2, layer2))
        return false;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            if (left.cell(x, y) != right.cell(x, y)) return false;
    return true;
}
} // namespace p2e

namespace {

using json = nlohmann::ordered_json;

// CHECK per field, so a failure names the one that was lost.
void compare(const p2e::Entity& was, const p2e::Entity& now)
{
    const auto& [id, parent, folder, name, enabled, saved, savedStateVersion, transform3d, transform2d, camera, mesh, sprite, spin, tilemap, animation,
                 player, trigger, mover, text, cameraFollow, light, fpsPlayer, collider, script, keyframes, skin, sector,
                 particles, vehicle, trackPoint, chaseCamera, joint, tag, prefab, prefabPart] = was;
    CHECK(id == now.id);
    CHECK(parent == now.parent);
    CHECK(folder == now.folder);
    CHECK(name == now.name);
    CHECK(enabled == now.enabled);
    CHECK(saved == now.saved);
    CHECK(savedStateVersion == now.savedStateVersion);
    CHECK(transform3d == now.transform3d);
    CHECK(transform2d == now.transform2d);
    CHECK(camera == now.camera);
    CHECK(mesh == now.mesh);
    CHECK(sprite == now.sprite);
    CHECK(spin == now.spin);
    CHECK(tilemap == now.tilemap);
    CHECK(animation == now.animation);
    CHECK(player == now.player);
    CHECK(trigger == now.trigger);
    CHECK(mover == now.mover);
    CHECK(text == now.text);
    CHECK(cameraFollow == now.cameraFollow);
    CHECK(light == now.light);
    CHECK(fpsPlayer == now.fpsPlayer);
    CHECK(collider == now.collider);
    CHECK(script == now.script);
    CHECK(keyframes == now.keyframes);
    CHECK(skin == now.skin);
    CHECK(sector == now.sector);
    CHECK(particles == now.particles);
    CHECK(vehicle == now.vehicle);
    CHECK(trackPoint == now.trackPoint);
    CHECK(chaseCamera == now.chaseCamera);
    CHECK(joint == now.joint);
    CHECK(tag == now.tag);
    CHECK(prefab == now.prefab);
    CHECK(prefabPart == now.prefabPart);
}

void compare(const p2e::Scene& was, const p2e::Scene& now)
{
    const auto& [environment, name, clearColor, music, folders, entities, fade, navigation,
                 residentSectors, sky, laps, showHud] = was;
    CHECK(sky.texture == now.sky.texture && sky.tint == now.sky.tint);
    CHECK(environment == now.environment);
    CHECK(name == now.name);
    CHECK(clearColor == now.clearColor);
    CHECK(music == now.music);
    CHECK(folders == now.folders);
    CHECK(fade == now.fade);
    CHECK(navigation == now.navigation);
    CHECK(residentSectors == now.residentSectors);
    CHECK(laps == now.laps);
    CHECK(showHud == now.showHud);
    CHECK(entities.size() == now.entities.size());
    for (std::size_t i = 0; i < entities.size() && i < now.entities.size(); i++) compare(entities[i], now.entities[i]);
}

// A scene in which every field of every component differs from its default.
// It exercises the document format only; the cooker would refuse the mixtures.
p2e::Scene full()
{
    p2e::Scene s;
    s.name = "Everything \xc3\xa9";
    s.clearColor = {1, 2, 3, 4};
    s.music = 0x1000;
    s.fade = 0.75f;
    s.navigation = true;
    s.residentSectors = 4;
    s.laps = 5;
    s.showHud = false;
    s.sky = {0x1001, {5, 6, 7, 8}};
    s.environment = {{10, 11, 12, 13}, {0.5f, 0.25f, -1}, {20, 21, 22, 23}, {30, 31, 32, 33}, 2.5f, 80};
    s.folders = {{0x4001, 0, "Level"}, {0x4002, 0x4001, "Props"}};

    p2e::Entity a; // 3D
    a.id = 0x2001;
    a.folder = 0x4002;
    a.name = "Three";
    a.enabled = false;
    a.tag = "tag";
    a.prefab = "prefabs/x.p2prefab";
    a.transform3d = p2e::Transform3D{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}};
    a.camera = p2e::Camera{70, 0.5f, 250};
    p2e::MeshRenderer m;
    m.mesh = 0x3001;
    m.texture = 0x3002;
    m.color = {9, 8, 7, 6};
    m.lighting = p2e::Lighting::Baked;
    m.blend = p2e::Blend::Additive;
    m.doubleSided = true;
    m.fog = false;
    m.tiling = 1.5f;
    m.lods = {{{0x3003, 10}, {0x3004, 20}}};
    m.cullDistance = 55;
    a.mesh = m;
    a.spin = p2e::Spin{{1, 2, 3}};
    a.light = p2e::PointLight{{4, 3, 2, 1}, 2.5f, 12};
    a.fpsPlayer = p2e::FpsPlayer{0.5f, 2, 1.75f, 0.25f, 5, 3, 6, 15, 30, 0x3005, 0x3006};
    a.collider = p2e::Collider{true, {1, -1, 2}, {3, 4, 5}};
    a.trigger = p2e::Trigger{p2e::TriggerKind::Switch, {3, 4}, "scenes/other.p2scene", 0x3007, 2.5f, 0x2002, true, true};
    a.mover = p2e::Mover{{1, 2, 3}, 4, true};
    a.script = p2e::Script{"behave", {1, 2, 3, 4}, 0x2002, "scenes/s.p2scene", 0x3008};
    a.keyframes = p2e::KeyframeAnimation{false, false, {{0, {1, 2, 3}, {4, 5, 6}, {2, 3, 4}}, {1.5f, {3, 2, 1}}}};
    a.skin = p2e::Skin{"wave", false, false, 2.5f, true, {{"wave", 0.25f, "hit"}, {"", 0, "start"}}};
    a.sector = p2e::Sector{{1, 2, 3}, 6.5f};
    a.particles = p2e::ParticleEmitter{0x3009, 200, 12.5f, 7, 2.5f, 0.5f, 3, 1.5f, 75, -2.5f, 0.5f, 1.25f,
                                       {9, 8, 7, 6}, {5, 4, 3, 2}, true, false};
    a.vehicle = p2e::Vehicle{p2e::Driver::Computer, 40, 9, 13, 31, 5, 90, 0.25f, 7, 2, 1.25f, 0.75f, 0.5f};
    a.trackPoint = p2e::TrackPoint{3, 7.5f, true};
    a.chaseCamera = p2e::ChaseCamera{0x2002, 8, 3, 4.5f};

    p2e::Entity b; // 2D, a child
    b.id = 0x2002;
    b.parent = 0x2001;
    b.joint = "handR";
    b.prefabPart = true;
    b.name = "Two";
    b.transform2d = p2e::Transform2D{{11, 12}, 13, {2, 3}};
    b.sprite = p2e::SpriteRenderer{0x4001, {16, 24}, {1, 2, 3, 4}, 7, true};
    p2e::Tilemap map;
    map.tileset = 0x4002;
    map.tileSize = {16, 24};
    map.columns = 8;
    map.rows = 2;
    map.width = 5;
    map.height = 3;
    map.setCell(0, 0, 1);
    map.setCell(4, 2, 16);
    map.flags = {1, 2, 4};
    map.color = {5, 6, 7, 8};
    map.layer = -3;
    b.tilemap = map;
    b.animation = p2e::SpriteAnimation{6, 3, 12.5f, {{{1, 2}, {3, 4}, {5, 6}, {7, 8}}}};
    b.player = p2e::Player{{7, 9}, 150, 400, 900, 500, true, 0x4003, 0x4004};
    b.trigger = p2e::Trigger{p2e::TriggerKind::Goal, {5, 6}, "scenes/next.p2scene", 0x4005};
    b.mover = p2e::Mover{{8, 9, 0}, 5, false};
    b.text = p2e::Text{"Score {v0}\nLine 2", 24, {4, 4, 4, 4}, 9, true, 0, 240.0f, 1, true};
    b.cameraFollow = p2e::CameraFollow{};
    b.particles = p2e::ParticleEmitter{0, 16, 0, 16, 3, 0, 120, 30, 180, 400, 12, 2, {1, 2, 3, 4}, {4, 3, 2, 1}, true, false};

    s.entities = {a, b};
    return s;
}

p2e::Scene reload(const p2e::Scene& s) { return p2e::sceneFromJson(p2e::sceneToJson(s)); }

bool refused(const std::string& text, const char* because)
{
    try {
        p2e::sceneFromJson(text);
    } catch (const std::exception& e) {
        return std::string(e.what()).find(because) != std::string::npos;
    }
    return false;
}

void components()
{
    const p2e::Scene s = full();
    const p2e::Scene back = reload(s);
    compare(s, back);
    CHECK(p2e::sceneToJson(back) == p2e::sceneToJson(s));
    // Every component key is written.
    const json j = json::parse(p2e::sceneToJson(s));
    std::size_t written = 0;
    std::set<std::string> types;
    for (const auto& e : j.at("entities"))
        for (const auto& [key, value] : e.at("components").items()) written++, types.insert(key);
    CHECK(written == 17 + 11 && types.size() == 25); // the two entities above
    for (const auto driver : {p2e::Driver::Pad, p2e::Driver::Computer, p2e::Driver::Script}) {
        p2e::Scene t = s;
        t.entities[0].vehicle->driver = driver;
        CHECK(reload(t).entities[0].vehicle->driver == driver);
    }
    for (const auto trigger : {p2e::TriggerKind::Collect, p2e::TriggerKind::Hazard, p2e::TriggerKind::Goal,
                               p2e::TriggerKind::Switch, p2e::TriggerKind::Script}) {
        p2e::Scene t = s;
        t.entities[0].trigger->kind = trigger;
        CHECK(reload(t).entities[0].trigger->kind == trigger);
    }
    for (const auto lighting : {p2e::Lighting::Unlit, p2e::Lighting::Lit, p2e::Lighting::Baked})
        for (const auto blend : {p2e::Blend::Opaque, p2e::Blend::Cutout, p2e::Blend::Alpha, p2e::Blend::Additive}) {
            p2e::Scene t = s;
            t.entities[0].mesh->lighting = lighting;
            t.entities[0].mesh->blend = blend;
            CHECK(reload(t).entities[0].mesh == t.entities[0].mesh);
        }
}

// What a save leaves out today. Each is harmless to the cooked game unless noted.
void omissions()
{
    p2e::Scene s = full();
    // Light and fog stay with a scene that has no mesh.
    s.entities[0].mesh.reset();
    CHECK(reload(s).environment == s.environment);

    s = full();
    s.entities[1].trigger->halfDepth = 3; // 3D only, and this one has no transform3d
    CHECK(reload(s).entities[1].trigger->halfDepth == p2e::Trigger{}.halfDepth);

    s.entities[0].collider->box = false; // a mesh collider has no box to keep
    CHECK(reload(s).entities[0].collider == p2e::Collider{});

    s = full();
    s.entities[0].mesh->lods = {{{0, 10}, {0x3004, 20}}}; // mesh 0 ends the list: the cooker ignores level 2
    // The level behind the gap is not moved up into use.
    CHECK(reload(s).entities[0].mesh->lods[0].mesh == 0);

    // A number that is not finite would be written as null, so it is not written.
    s = full();
    s.entities[0].transform3d->position[0] = std::numeric_limits<float>::quiet_NaN();
    CHECK(refused(p2e::sceneToJson(s), "Malformed scene"));
    bool threw = false;
    try {
        p2e::requireNumbers(p2e::sceneToJson(s));
    } catch (const std::exception& e) {
        threw = std::string(e.what()).find("not a number") != std::string::npos;
    }
    CHECK(threw);
}

// Unknown data: ignored on load without a word, and gone after a save. Unknown
// values of known keys, and newer file versions, are refused.
void unknownScene()
{
    const p2e::Scene s = full();
    json j = json::parse(p2e::sceneToJson(s));
    j["futureSceneKey"] = 1;
    j["environment"]["futureSky"] = 1;
    j["entities"][0]["futureEntityKey"] = "x";
    j["entities"][0]["components"]["futureComponent"] = {{"power", 9}};
    j["entities"][0]["components"]["meshRenderer"]["futureMaterial"] = true;
    j["entities"][1]["components"]["spriteAnimation"]["clips"]["futureClip"] = {0, 1};
    const p2e::Scene loaded = p2e::sceneFromJson(j.dump());
    compare(s, loaded);
    CHECK(p2e::sceneToJson(loaded) == p2e::sceneToJson(s));
    CHECK(p2e::sceneToJson(loaded).find("future") == std::string::npos);

    const auto with = [&](auto&& change) {
        json bad = json::parse(p2e::sceneToJson(s));
        change(bad);
        return bad.dump();
    };
    CHECK(refused(with([](json& x) { x["version"] = 2; }), "newer Mercury Engine"));
    CHECK(refused(with([](json& x) { x["entities"][0]["components"]["trigger"]["kind"] = "portal"; }), "Unknown trigger kind"));
    CHECK(refused(with([](json& x) { x["entities"][0]["components"]["meshRenderer"]["lighting"] = "toon"; }), "Unknown lighting"));
    CHECK(refused(with([](json& x) { x["entities"][0]["components"]["meshRenderer"]["blend"] = "screen"; }), "Unknown blend"));
    CHECK(refused(with([](json& x) { x["entities"][0]["components"]["collider"]["shape"] = "capsule"; }), "Unknown collider shape"));
    CHECK(refused(with([](json& x) { x["entities"][1]["id"] = x["entities"][0]["id"]; }), "Duplicate or zero"));

    // Older files: a mover offset of two numbers.
    const p2e::Scene old = p2e::sceneFromJson(with([](json& x) { x["entities"][1]["components"]["mover"]["offset"] = {3, 4}; }));
    CHECK((old.entities[1].mover->offset == std::array<float, 3>{3, 4, 0}));
}

void projectFiles(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Round trip");
    project.gameId = "round-trip";
    project.startupScene = "scenes/other.p2scene";
    project.hudScene = "scenes/hud.p2scene";
    project.budget = {"custom", 30, 1234, 567, 21, 7, 2.5f, 1000, 900, 8000, 3000};
    p2e::saveProject(project);
    const auto file = dir / "project.p2proj";
    p2e::Project loaded = p2e::loadProject(file);
    {
        const auto& [formatVersion, budget, features, root, name, gameId, startupScene, hudScene, assets] = loaded;
        CHECK(formatVersion == p2e::kProjectVersion);
        CHECK(features == p2e::kDefaultFeatures);
        CHECK(budget == project.budget);
        CHECK(fs::equivalent(root, dir));
        CHECK(name == project.name);
        CHECK(gameId == project.gameId);
        CHECK(startupScene == project.startupScene);
        CHECK(hudScene == project.hudScene);
        CHECK(assets.size() == 5); // built-ins only
    }

    json j = json::parse(p2e::readFile(file));
    j["futureSettings"] = {"x"};
    j["budget"]["futureLimit"] = 5;
    p2e::writeFileAtomic(file, j.dump());
    loaded = p2e::loadProject(file);
    CHECK(loaded.budget == project.budget && loaded.name == project.name);
    p2e::saveProject(loaded);
    CHECK(p2e::readFile(file).find("futureSettings") == std::string::npos); // silently dropped
    CHECK(p2e::readFile(file).find("futureLimit") == std::string::npos);

    // A profile name it does not know keeps the numbers but not the name.
    j = json::parse(p2e::readFile(file));
    j["budget"]["profile"] = "huge4d";
    p2e::writeFileAtomic(file, j.dump());
    loaded = p2e::loadProject(file);
    CHECK(loaded.budget.name == "balanced3d" && loaded.budget.sceneTriangles == 1234);

    j["version"] = p2e::kProjectVersion + 1;
    p2e::writeFileAtomic(file, j.dump());
    bool threw = false;
    try {
        p2e::loadProject(file);
    } catch (const std::exception& e) {
        threw = std::string(e.what()).find("newer Mercury Engine") != std::string::npos;
    }
    CHECK(threw);

    // Asset sidecars: unknown keys survive, because the file is edited in place.
    project.startupScene = "scenes/main.p2scene";
    p2e::writeFileAtomic(dir / "in.wav", "not read by the import");
    const p2e::Id sound = project.importAsset(dir / "in.wav");
    p2e::writeFileAtomic(dir / "in.tga", "not read by the import");
    const p2e::Id texture = project.importAsset(dir / "in.tga");
    const fs::path meta = dir / "assets" / "in.tga.meta";
    json sidecar = json::parse(p2e::readFile(meta));
    sidecar["futureSetting"] = 3;
    sidecar["format"] = "astc";
    p2e::writeFileAtomic(meta, sidecar.dump());
    project.scanAssets();
    CHECK(project.findAsset(texture)->format == p2e::TextureFormat::Rgba32); // unknown format: the default
    project.setTextureFormat(texture, p2e::TextureFormat::Indexed8);
    CHECK(p2e::readFile(meta).find("futureSetting") != std::string::npos);
    const p2e::Project again = p2e::loadProject((p2e::saveProject(project), file));
    CHECK(again.assets == project.assets && again.findAsset(sound) && again.assets.size() == 7);
}

// Which modules a project uses, and the cooker holding content to it.
void features(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Features");
    const auto file = dir / "project.p2proj";
    CHECK(project.features == p2e::kDefaultFeatures && !(project.features & p2e::kFeatureNetwork));
    CHECK(p2e::withFeature(p2e::kAllFeatures, p2e::kFeatureAudio, false) ==
          (p2e::kAllFeatures & ~(p2e::kFeatureAudio | p2e::kFeatureMusicStream)));
    CHECK(p2e::withFeature(0, p2e::kFeatureMusicStream, true) == (p2e::kFeatureAudio | p2e::kFeatureMusicStream));
    // Networking needs no 3D: a 2D game's client stays without it.
    CHECK(p2e::withFeature(0, p2e::kFeatureNetwork, true) == p2e::kFeatureNetwork);
    CHECK(p2e::withFeature(p2e::kAllFeatures, p2e::kFeature3D, false) & p2e::kFeatureNetwork);

    project.features = p2e::kFeature3D | p2e::kFeatureSave;
    p2e::saveProject(project);
    CHECK(p2e::loadProject(file).features == project.features);

    json j = json::parse(p2e::readFile(file));
    j["features"] = {"music-stream"}; // what it needs comes with it
    p2e::writeFileAtomic(file, j.dump());
    CHECK(p2e::loadProject(file).features == (p2e::kFeatureAudio | p2e::kFeatureMusicStream));

    const auto refusedProject = [&](const char* message) {
        try {
            p2e::loadProject(file);
        } catch (const std::exception& e) {
            return std::string(e.what()).find(message) != std::string::npos;
        }
        return false;
    };
    j["features"] = {"2d", "hovercraft"};
    p2e::writeFileAtomic(file, j.dump());
    CHECK(refusedProject("hovercraft"));
    j["features"] = "2d";
    p2e::writeFileAtomic(file, j.dump());
    CHECK(refusedProject("must be a list"));

    j["version"] = 2; // before features: everything, whatever the file says
    p2e::writeFileAtomic(file, j.dump());
    CHECK(p2e::loadProject(file).features == p2e::kDefaultFeatures);

    // The starter scene has a cube, a camera and a sprite.
    const p2e::Scene scene = p2e::loadScene(project);
    const auto cookFails = [&](unsigned with, const char* message) {
        project.features = with;
        try {
            p2e::cook(project, scene);
        } catch (const std::exception& e) {
            return std::string(e.what()).find(message) != std::string::npos;
        }
        return false;
    };
    CHECK(cookFails(p2e::kAllFeatures & ~p2e::kFeature2D, "the 2D feature turned off"));
    CHECK(cookFails(p2e::kAllFeatures & ~p2e::kFeature3D, "the 3D feature turned off"));
    project.features = p2e::kFeature2D | p2e::kFeature3D;
    CHECK(p2e::cook(project, scene).blockers.empty()); // it needs nothing else
    // A platform capability: the PAK is the same with it and without.
    const auto plain = p2e::cook(project, scene).pak;
    project.features |= p2e::kFeatureNetwork;
    CHECK(p2e::cook(project, scene).pak == plain);
}

// The PS2Build file an export gets, for every mix of features, from the real template.
void buildFile()
{
    const std::string source = p2e::readFile(fs::path(P2E_FIXTURE_DIR) / ".." / ".." / "runtime" / "ps2" / "staged.yaml");
    for (unsigned mask = 0; mask <= p2e::kAllFeatures; ++mask) {
        const unsigned on = p2e::resolveFeatures(mask);
        const std::string yaml = p2e::stagedBuildFile(source, mask);
        const auto has = [&](const char* text) { return yaml.find(text) != std::string::npos; };
        const bool audio = on & p2e::kFeatureAudio, stream = on & p2e::kFeatureMusicStream;
        const bool save = on & p2e::kFeatureSave, mmce = on & p2e::kFeatureMmce;
        CHECK(has(on & p2e::kFeature2D ? "P2E_FEATURE_2D=1" : "P2E_FEATURE_2D=0"));
        CHECK(has(audio ? "P2E_FEATURE_AUDIO=1" : "P2E_FEATURE_AUDIO=0"));
        CHECK(has(stream ? "P2E_FEATURE_MUSIC_STREAM=1," : "P2E_FEATURE_MUSIC_STREAM=0,"));
        CHECK(has(mmce ? "P2E_MMCE=1" : "P2E_MMCE=0"));
        CHECK(has("ps2/ee/*.vcl") == static_cast<bool>(on & p2e::kFeature3D));
        CHECK(has("pad, mc, cdvd") == save && has("pad, cdvd") == !save);
        CHECK(has("name: p2audio") == audio && has("libsd, p2audio, p2probe") == audio);
        CHECK(has("ps2/iop/stream.c") == stream && has("ioman, sysclib") == stream);
        CHECK(has("mmceman") == mmce && has("mcserv") == (mmce && save));
        CHECK(has("name: p2probe") && has("iomanx, bdm, bdmfs_fatfs, usbd, usbmass_bd"));
        // Off, the network leaves nothing in the file but the switch itself.
        const bool network = on & p2e::kFeatureNetwork;
        CHECK(has(network ? "P2E_FEATURE_NETWORK=1" : "P2E_FEATURE_NETWORK=0"));
        CHECK(has("ps2/net/*.c") == network && has("net/src/netplay.c") == network);
        CHECK(has("net/src/netparty.c") == network);
        CHECK(has("net/src/netarena.c") == (network && (on & p2e::kFeature3D)));
        CHECK(has("net/src/predict.c") == (network && (on & p2e::kFeature3D)));
        CHECK(has("common/include, net/include") == network && has("libs: [ps2ip, netman, graph") == network);
        CHECK(has("dev9, netman, smap") == network);
        // A client of the race has the race's sources in place of the arena's; otherwise neither is the other's.
        CHECK(has("P2E_NET_RACE=0") && !has("net/src/netrace.c"));
        {
            const std::string racing = p2e::stagedBuildFile(source, mask, true);
            const auto in = [&](const char* text) { return racing.find(text) != std::string::npos; };
            const bool raced = network && (on & p2e::kFeature3D) && (on & p2e::kFeatureVehicles);
            CHECK(in(raced ? "P2E_NET_RACE=1" : "P2E_NET_RACE=0"));
            CHECK(in("net/src/netrace.c") == raced);
            CHECK(in("net/src/netarena.c") == (network && (on & p2e::kFeature3D) && !raced));
            CHECK(in("net/src/predict.c") == (network && (on & p2e::kFeature3D) && !raced));
            CHECK(in("net/src/netparty.c") == network && in("net/src/netplay.c") == network);
        }
    }
    bool refused = false;
    try {
        p2e::stagedBuildFile("targets: []\n", p2e::kAllFeatures);
    } catch (const std::exception&) {
        refused = true;
    }
    CHECK(refused); // a runtime this editor does not know
}

} // namespace

void roundTripTests(const fs::path& dir)
{
    components();
    omissions();
    unknownScene();
    projectFiles(dir);
    buildFile();
    features(dir / "features");
}
