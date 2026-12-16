#include <string>
#include <vector>

#include "store.hpp"
#include "areas.hpp"
#include "harness.hpp"

// --- The gameplay sample, with the behaviours it ships --------------------------
namespace sample {

struct Play {
    p2e::Project project;
    p2e::CookResult cooked;
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld world{};
    P2eGame game{};
    play::Store store;
    P2eStorage storage{};
    p2e::Scene document; // of the loaded scene
    std::vector<p2e::Id> ids;

    explicit Play(const fs::path& dir) : project(p2e::createGameplayProject(dir, "Lantern Keeper"))
    {
        cooked = p2e::cook(project, p2e::loadScene(project));
        CHECK(cooked.blockers.empty() && cooked.warnings.empty());
        data = aligned(cooked.pak);
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        arena.resize(p2e_pak_world_memory(&pak) / 16 + 1);
        storage = store.storage();
        start(pak.header->startup_scene);
    }
    void start(std::uint32_t entry)
    {
        CHECK(p2e_world_init(&world, &pak, entry, arena.data(), arena.size() * 16) == P2E_OK);
        CHECK(p2e_world_bind(&world, p2e_behaviours, p2e_behaviour_count, &game) == 0);
        for (const auto& scene : cooked.scenes)
            if (scene.entry == entry) {
                document = p2e::loadScene(project, scene.path);
                ids = scene.entities;
            }
    }
    // One step as a platform runs it, following scene changes.
    void step(std::uint32_t buttons = 0)
    {
        P2eInput input{};
        input.buttons = buttons;
        p2e_world_update(&world, 1.0f / 60.0f, &input);
        p2e_save_service(&world, &storage);
        world.sound_count = 0;
        if (world.next_scene != P2E_NONE) start(world.next_scene);
    }
    void steps(int n, std::uint32_t buttons = 0)
    {
        for (int i = 0; i < n; i++) step(buttons);
    }
    std::uint32_t at(const char* name) const
    {
        for (std::size_t i = 0; i < ids.size(); i++)
            if (document.find(ids[i])->name == name) return static_cast<std::uint32_t>(i);
        CHECK(!"no such entity");
        return 0;
    }
    // Puts the player on an entity and steps once.
    void visit(const char* name)
    {
        float to[3];
        p2e_world_position(&world, at(name), to);
        float* player = p2e_position(&world, p2e_player(&world));
        player[0] = to[0];
        player[1] = to[1];
        step();
    }
    void leave()
    {
        float* player = p2e_position(&world, p2e_player(&world));
        player[0] = 112;
        player[1] = 304;
        step();
    }
    bool shown(const char* name) const { return p2e_enabled(&world, at(name)); }
    int flies() const
    {
        int n = 0;
        for (std::uint32_t e = P2E_NONE; (e = p2e_find(&world, p2e_hash("firefly"), e)) != P2E_NONE;) n += p2e_enabled(&world, e);
        return n;
    }
};

// Every goal can be walked to from the start.
static void reachable(const p2e::Scene& scene)
{
    const p2e::Tilemap* map = nullptr;
    const p2e::Entity* player = nullptr;
    for (const auto& e : scene.entities) {
        if (e.tilemap) map = &*e.tilemap;
        if (e.player) player = &e;
    }
    CHECK(map && player);
    const auto cell = [](float v) { return static_cast<int>(v / 32); };
    std::vector<int> seen(static_cast<std::size_t>(map->width * map->height), 0), queue;
    const auto visit = [&](int x, int y) {
        const std::uint16_t tile = map->cell(x, y);
        if (x < 0 || y < 0 || x >= map->width || y >= map->height || seen[static_cast<std::size_t>(y * map->width + x)] ||
            (tile && (map->flags[tile - 1] & P2E_TILE_SOLID)))
            return;
        seen[static_cast<std::size_t>(y * map->width + x)] = 1;
        queue.push_back(y * map->width + x);
    };
    visit(cell(player->transform2d->position[0]), cell(player->transform2d->position[1]));
    for (std::size_t i = 0; i < queue.size(); i++) {
        const int x = queue[i] % map->width, y = queue[i] / map->width;
        visit(x + 1, y);
        visit(x - 1, y);
        visit(x, y + 1);
        visit(x, y - 1);
    }
    for (const char* goal : {"Lantern 1", "Lantern 2", "Lantern 3", "Well", "Exit"}) {
        const p2e::Entity* target = nullptr;
        for (const auto& e : scene.entities)
            if (e.name == goal) target = &e;
        CHECK(target);
        // Lanterns sit a little above the tile they stand on.
        const int x = cell(target->transform2d->position[0]), y = cell(target->transform2d->position[1] + 16);
        CHECK(seen[static_cast<std::size_t>(y * map->width + x)] || seen[static_cast<std::size_t>((y - 1) * map->width + x)]);
    }
}

static void run(const fs::path& dir)
{
    Play game(dir);
    const std::uint32_t title = game.world.scene_entry;

    // Continue with nothing saved says so.
    game.steps(30);
    CHECK(!game.shown("No save"));
    CHECK(p2e_focused(&game.world) == game.at("New"));
    game.step(P2E_PAD_DOWN);
    CHECK(p2e_focused(&game.world) == game.at("Continue"));
    game.step(P2E_PAD_CROSS);
    game.steps(2);
    CHECK(game.shown("No save") && game.world.scene_entry == title);
    game.steps(120);
    CHECK(!game.shown("No save"));

    game.step(P2E_PAD_UP);
    game.step(P2E_PAD_CROSS);
    game.steps(40, P2E_PAD_CROSS); // held across the fade
    const std::uint32_t garden = game.world.scene_entry;
    CHECK(garden != title);
    CHECK(p2e_focused(&game.world) == P2E_NONE);
    reachable(game.document);

    // Fireflies come and go from a pool of ten.
    game.steps(120);
    CHECK(game.flies() > 0 && game.flies() <= 10);
    float wisp[3], later[3];
    p2e_world_position(&game.world, game.at("Wisp 1"), wisp);
    game.steps(30);
    p2e_world_position(&game.world, game.at("Wisp 1"), later);
    CHECK(wisp[0] != later[0] || wisp[1] != later[1]);

    // The exit refuses until the lanterns are lit.
    game.visit("Exit");
    game.step();
    CHECK(game.shown("Hint") && game.world.scene_entry == garden && game.world.pending_scene == P2E_NONE);
    game.leave();

    game.visit("Lantern 1");
    game.leave();
    game.visit("Lantern 1"); // lighting it again counts once
    game.leave();
    CHECK(game.game.var[0] == 1);
    game.visit("Well");
    game.step();
    CHECK(game.game.status == P2E_SAVE_OK && game.shown("Saved") && game.store.writes == 1);
    game.leave();
    CHECK(p2e_position(&game.world, p2e_player(&game.world))[0] == 112);
    game.visit("Lantern 2");
    const float bars = p2e_position(&game.world, game.at("Gate"))[1];
    game.visit("Lantern 3");
    CHECK(game.game.var[0] == 3);
    game.leave();
    game.steps(90);
    CHECK(p2e_position(&game.world, game.at("Gate"))[1] < bars - 50);
    CHECK(!game.shown("Saved"));

    game.visit("Exit");
    game.steps(40);
    CHECK(game.world.scene_entry == title && game.game.var[1] == 1);

    // Continue resumes the garden as it was saved: one lantern lit.
    game.steps(10);
    CHECK(p2e_focused(&game.world) == game.at("New"));
    game.step(P2E_PAD_DOWN);
    game.step(P2E_PAD_CROSS);
    game.steps(5);
    CHECK(game.world.scene_entry == garden && game.game.var[0] == 1);
    CHECK(game.world.clips[game.at("Lantern 1")] != game.world.clips[game.at("Lantern 2")]);
}

// Prefabs: instances keep their identity when the prefab changes.
static void prefabs(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "Prefabs");
    p2e::Scene scene;
    p2e::Entity root, child, plate;
    root.id = p2e::newId();
    root.name = "Trap";
    root.transform2d = p2e::Transform2D{{10, 20}};
    root.script = p2e::Script{"spikes"};
    child.id = p2e::newId();
    child.parent = root.id;
    child.name = "Spikes";
    child.transform2d = p2e::Transform2D{{0, 8}};
    child.mover = p2e::Mover{};
    child.mover->triggered = true;
    plate.id = p2e::newId();
    plate.parent = root.id;
    plate.name = "Plate";
    plate.transform2d = p2e::Transform2D{};
    plate.trigger = p2e::Trigger{p2e::TriggerKind::Switch};
    plate.trigger->target = child.id;
    scene.entities = {root, child, plate};
    const std::string path = p2e::savePrefab(project, scene, root.id, "trap");
    CHECK(path == "prefabs/trap.p2prefab" && p2e::prefabFiles(project) == std::vector<std::string>{path});

    p2e::Scene level;
    const p2e::Id first = p2e::instantiatePrefab(level, p2e::loadPrefab(project, path), path, 0);
    const p2e::Id second = p2e::instantiatePrefab(level, p2e::loadPrefab(project, path), path, 0);
    CHECK(first != second && level.entities.size() == 6);
    const auto part = [&](p2e::Id instance, const char* name) -> p2e::Entity* {
        for (auto& e : level.entities)
            if (e.parent == instance && e.name == name) return &e;
        return nullptr;
    };
    CHECK(part(first, "Plate") && part(second, "Plate"));
    CHECK(part(first, "Plate")->trigger->target == part(first, "Spikes")->id); // references stay inside
    CHECK(part(second, "Plate")->trigger->target == part(second, "Spikes")->id);
    CHECK(p2e::cook(project, level).blockers.empty());

    level.find(second)->name = "Far trap";
    level.find(second)->transform2d->position = {300, 40};
    level.find(second)->script->params[0] = 7;
    const p2e::Id spikes = part(second, "Spikes")->id;
    p2e::Entity mine; // added by hand under an instance
    mine.id = p2e::newId();
    mine.parent = spikes;
    mine.name = "Mine";
    level.entities.push_back(mine);

    scene.entities[0].transform2d->position = {999, 999};
    scene.entities[1].transform2d->position = {0, 16};
    scene.entities.pop_back(); // the plate goes
    p2e::savePrefab(project, scene, root.id, "trap");
    CHECK(p2e::updateInstances(level, p2e::loadPrefab(project, path), path) == 2);
    CHECK(level.entities.size() == 5 && !part(first, "Plate") && !part(second, "Plate"));
    CHECK(level.find(second)->name == "Far trap" && level.find(second)->transform2d->position[0] == 300);
    CHECK(level.find(second)->script->params[0] == 7);
    CHECK(part(second, "Spikes") && part(second, "Spikes")->id == spikes);
    CHECK(part(second, "Spikes")->transform2d->position[1] == 16);
    CHECK(level.find(mine.id) && level.find(mine.id)->parent == spikes);
    CHECK(p2e::sceneToJson(p2e::sceneFromJson(p2e::sceneToJson(level))) == p2e::sceneToJson(level));

    bool refused = false;
    try { p2e::savePrefab(project, scene, root.id, "../outside"); } catch (const std::exception&) { refused = true; }
    CHECK(refused);
    refused = false;
    try { p2e::loadPrefab(project, "../outside.p2prefab"); } catch (const std::exception&) { refused = true; }
    CHECK(refused);
}

} // namespace sample

void sampleTests(const fs::path& dir) { sample::run(dir); }
void prefabTests(const fs::path& dir) { sample::prefabs(dir); }
