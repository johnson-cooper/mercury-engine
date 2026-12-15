#include <cstring>

#include "store.hpp"
#include "areas.hpp"
#include "harness.hpp"

// --- Gameplay -----------------------------------------------------------------
namespace play {

enum { Starts, Updates, Ticks, Entered, Left, Pings, Destroyed, BulletStarts, Spawned, Refused, Stale };

static void add(P2eWorld* w, int var) { p2e_set_var(w, var, p2e_var(w, var) + 1); }

static const P2eBehaviour table[] = {
    {"counter",
     [](P2eWorld* w, P2eScript* s) {
         add(w, Starts);
         p2e_timer(w, s->entity, p2e_hash("tick"), 0.1f, 1);
     },
     [](P2eWorld* w, P2eScript*, float) { add(w, Updates); }, nullptr,
     [](P2eWorld* w, P2eScript*, const P2eEvent* e) {
         if (e->name == p2e_hash("tick")) add(w, Ticks);
         if (e->name == p2e_hash("ping")) add(w, Pings);
     },
     nullptr},
    {"zone", nullptr, nullptr, [](P2eWorld* w, P2eScript*, int entered) { add(w, entered ? Entered : Left); }, nullptr, nullptr},
    {"bullet",
     [](P2eWorld* w, P2eScript* s) {
         add(w, BulletStarts);
         if (s->state.i[0] != 0) add(w, Stale);
         p2e_timer(w, s->entity, p2e_hash("die"), 0.2f, 0);
     },
     [](P2eWorld* w, P2eScript* s, float dt) {
         s->state.i[0]++;
         p2e_position(w, s->entity)[0] += s->param[0] * dt;
     },
     nullptr,
     [](P2eWorld* w, P2eScript* s, const P2eEvent* e) {
         if (e->name == p2e_hash("die")) p2e_despawn(w, s->entity);
     },
     [](P2eWorld* w, P2eScript*) { add(w, Destroyed); }},
    {"spawner", nullptr, nullptr, nullptr,
     [](P2eWorld* w, P2eScript*, const P2eEvent* e) {
         if (e->name == p2e_hash("fire")) add(w, p2e_spawn(w, p2e_hash("bullet")) == P2E_NONE ? Refused : Spawned);
     },
     nullptr},
    {"door", nullptr, nullptr, nullptr,
     [](P2eWorld* w, P2eScript* s, const P2eEvent* e) {
         if (e->name == p2e_hash("go")) p2e_load_scene(w, s->ref);
         if (e->name == p2e_hash("save")) p2e_request_save(w, 1);
         if (e->name == p2e_hash("load")) p2e_request_load(w, 1);
     },
     nullptr},
};
constexpr std::uint32_t tableSize = sizeof table / sizeof table[0];

static p2e::Entity entity2d(p2e::Scene& scene, const char* name, float x, float y, const char* behaviour = nullptr)
{
    p2e::Entity e;
    e.id = p2e::newId();
    e.name = name;
    e.transform2d = p2e::Transform2D{{x, y}};
    if (behaviour) e.script = p2e::Script{behaviour};
    scene.entities.push_back(e);
    return e;
}
struct Run {
    std::vector<Block> data, arena;
    P2ePak pak{};
    P2eWorld world{};
    P2eGame game{};

    Run(const p2e::CookResult& cooked)
    {
        data = aligned(cooked.pak);
        CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
        start(pak.header->startup_scene);
    }
    std::uint32_t start(std::uint32_t scene)
    {
        const std::size_t need = p2e_world_memory(&pak, scene);
        arena.assign(need / 16, {}); // exact, so the sanitizer sees an overrun
        CHECK(p2e_world_init(&world, &pak, scene, arena.data(), need) == P2E_OK);
        return p2e_world_bind(&world, table, tableSize, &game);
    }
    void steps(int n, std::uint32_t buttons = 0)
    {
        P2eInput input{};
        input.buttons = buttons;
        for (int i = 0; i < n; i++) p2e_world_update(&world, 1.0f / 60.0f, &input);
    }
    int var(int i) const { return game.var[i]; }
    void send(const char* name) { p2e_send(&world, P2E_NONE, p2e_hash(name), 0); }
};

static void run(const fs::path& dir)
{
    p2e::Project project = p2e::createProject(dir, "A project with a name longer than the title field");
    p2e::Scene second;
    second.name = "Second";
    entity2d(second, "Counter", 0, 0, "counter");
    p2e::saveScene(project, second, "scenes/second.p2scene");

    p2e::Scene scene;
    scene.fade = 0.5f;
    entity2d(scene, "Counter", 10, 10, "counter");
    p2e::Entity player = entity2d(scene, "Player", 0, 100);
    scene.entities.back().player = p2e::Player{{8, 8}, 200, 0, 0, 0, true};
    entity2d(scene, "Zone", 60, 100, "zone");
    scene.entities.back().trigger = p2e::Trigger{p2e::TriggerKind::Script, {10, 10}};
    entity2d(scene, "Spawner", 0, 0, "spawner");
    for (int i = 0; i < 3; i++) {
        entity2d(scene, "Bullet", 100, 200.0f + i * 20, "bullet");
        scene.entities.back().tag = "bullet";
        scene.entities.back().enabled = false;
        scene.entities.back().script->params[0] = 60;
    }
    entity2d(scene, "Lift", 300, 300);
    scene.entities.back().keyframes = p2e::KeyframeAnimation{false, true, {{0}, {1, {100, 0, 0}, {0, 0, 90}, {2, 2, 2}}}};
    entity2d(scene, "Door", 0, 0, "door");
    scene.entities.back().script->scene = "scenes/second.p2scene";
    entity2d(scene, "Ghost", 0, 0, "nobody");
    entity2d(scene, "Score", 0, 0);
    scene.entities.back().text = p2e::Text{"N={v0} {v63}{v7", 16};

    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty());
    CHECK(cooked.behaviours.count("counter") && cooked.behaviours.count("nobody"));
    CHECK(p2e::sceneToJson(p2e::sceneFromJson(p2e::sceneToJson(scene))) == p2e::sceneToJson(scene));

    Run r(cooked);
    CHECK(std::strlen(r.pak.header->title) == 31);
    CHECK(r.start(r.pak.header->startup_scene) == 1); // "nobody" is not registered
    constexpr std::uint32_t lift = 7, bullet = 4;

    CHECK(r.world.fade == 1.0f);
    r.steps(60);
    CHECK(r.world.fade == 0.0f);
    CHECK(r.var(Starts) == 1 && r.var(Updates) == 60);
    CHECK(r.var(Ticks) >= 9 && r.var(Ticks) <= 10);
    CHECK(r.var(BulletStarts) == 0); // disabled entities do not run

    // Keyframes: finished at the last key, relative to the authored transform.
    r.steps(1); // sixty float steps add up to just under a second
    CHECK(std::fabs(r.world.entities[lift].position[0] - 400) < 0.01f);
    CHECK(std::fabs(r.world.entities[lift].scale[0] - 2) < 0.01f);
    CHECK(!p2e_playing(&r.world, lift));
    p2e_play(&r.world, lift);
    r.steps(30);
    CHECK(std::fabs(r.world.entities[lift].position[0] - 350) < 2.0f);
    CHECK(std::fabs(r.world.entities[lift].rotation[2] - std::sin(0.3927f)) < 0.02f); // about 45 degrees
    p2e_stop(&r.world, lift);
    r.steps(10);
    CHECK(std::fabs(r.world.entities[lift].position[0] - 350) < 2.0f);

    // A pool of three: the fourth request is refused.
    for (int i = 0; i < 4; i++) r.send("fire");
    r.steps(1);
    CHECK(r.var(Spawned) == 3 && r.var(Refused) == 1);
    r.steps(2);
    CHECK(r.var(BulletStarts) == 3);
    CHECK(p2e_enabled(&r.world, bullet) && r.world.entities[bullet].position[0] > 100);
    r.steps(20);
    CHECK(r.var(Destroyed) == 3 && !p2e_enabled(&r.world, bullet));
    r.send("fire"); // reused, with fresh state at the authored place
    r.steps(1);
    CHECK(r.var(Spawned) == 4 && r.world.entities[bullet].position[0] == 100);
    r.steps(1);
    CHECK(r.var(Stale) == 0);
    p2e_despawn(&r.world, bullet);
    p2e_despawn(&r.world, bullet); // a second time does nothing
    CHECK(r.var(Destroyed) == 4);

    // Contact is reported once on entering and once on leaving.
    r.steps(60, P2E_PAD_RIGHT);
    CHECK(r.var(Entered) == 1 && r.var(Left) == 1);

    // Bounded queues count what they drop. A timer that falls due meanwhile waits.
    const int ticks = r.var(Ticks);
    p2e_timer(&r.world, 0, p2e_hash("tick"), 0, 0);
    for (int i = 0; i < 40; i++) r.send("ping");
    CHECK(r.world.dropped_events == 8);
    r.steps(1);
    CHECK(r.var(Pings) == 32 && r.var(Ticks) == ticks);
    r.steps(1);
    CHECK(r.var(Ticks) == ticks + 1);
    for (int i = 0; i < 40; i++) p2e_timer(&r.world, 0, 1000 + i, 5, 0);
    CHECK(r.world.dropped_events == 8 + 8); // 32 slots, all free again

    // Text shows variables.
    Recorder rec;
    r.game.var[0] = -12;
    r.game.var[63] = 345;
    r.world.fade = 0;
    draw(r.world, rec);
    CHECK(rec.sprites == 11); // "N=-12 345{V7" without the space

    // Saving: two files take turns, and a damaged one is stepped over.
    Store store;
    const P2eStorage storage = store.storage();
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &r.game, &r.world.next_scene) == P2E_SAVE_EMPTY);
    r.world.next_scene = P2E_NONE;
    r.game.var[20] = 1;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_OK && store.files.count("slot0a.sav"));
    r.game.var[20] = 2;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_OK && store.files.count("slot0b.sav"));
    r.game.var[20] = 3;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_OK && store.files.size() == 2);
    P2eGame loaded{};
    std::uint32_t at = 0;
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &at) == P2E_SAVE_OK && loaded.var[20] == 3 && at == r.world.scene_entry);
    store.files["slot0a.sav"][40] ^= 1; // the newest
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &at) == P2E_SAVE_OK && loaded.var[20] == 2);
    store.keep = 100; // the card keeps only part of the next write
    r.game.var[20] = 4;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_IO_ERROR);
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &at) == P2E_SAVE_OK && loaded.var[20] == 2);
    store.keep = -1;
    store.writeError = P2E_SAVE_FULL;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_FULL);
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &at) == P2E_SAVE_OK && loaded.var[20] == 2);
    store.writeError = 0;
    store.readError = P2E_SAVE_NO_DEVICE;
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_NO_DEVICE);
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &loaded, &at) == P2E_SAVE_NO_DEVICE);
    CHECK(p2e_save_slot(nullptr, &r.world, 0) == P2E_SAVE_NO_DEVICE);
    store.readError = 0;
    store.files["slot2a.sav"] = {1, 2, 3};
    CHECK(p2e_load_slot(&storage, &r.pak, 2, &loaded, &at) == P2E_SAVE_CORRUPT);
    CHECK(p2e_save_slot(&storage, &r.world, 3) == P2E_SAVE_IO_ERROR);
    {
        P2eSaveFile file;
        std::memcpy(&file, store.files["slot0b.sav"].data(), sizeof file);
        CHECK(p2e_save_valid(&file, sizeof file, r.pak.header->game_id));
        CHECK(!p2e_save_valid(&file, sizeof file, r.pak.header->game_id + 1)); // another game's
    }

    // Through scripts: change scene with a fade, save there, load back into it.
    r.start(r.pak.header->startup_scene);
    r.steps(60);
    r.send("go");
    r.steps(1);
    CHECK(r.world.pending_scene != P2E_NONE && r.world.next_scene == P2E_NONE);
    const int before = r.var(Updates);
    r.steps(31);
    CHECK(r.world.next_scene != P2E_NONE && r.world.fade == 1.0f && r.var(Updates) == before);
    const std::uint32_t secondEntry = r.world.next_scene;
    r.game.var[20] = 77;
    r.start(secondEntry);
    CHECK(r.world.scene_entry == secondEntry && r.var(20) == 77); // variables outlive scenes
    CHECK(p2e_save_slot(&storage, &r.world, 1) == P2E_SAVE_OK);
    r.start(r.pak.header->startup_scene);
    r.game.var[20] = 0;
    r.send("load");
    r.steps(1);
    p2e_save_service(&r.world, &storage);
    CHECK(r.game.status == P2E_SAVE_OK && r.world.next_scene == secondEntry && r.var(20) == 77);
    r.start(r.pak.header->startup_scene);
    const int writes = store.writes;
    for (int i = 0; i < 5; i++) { // asking every step writes once a second
        r.send("save");
        r.steps(1);
        p2e_save_service(&r.world, &storage);
    }
    CHECK(store.writes == writes + 1);

    // Mistakes in the document are reported.
    const auto rejected = [&](auto&& change) {
        p2e::Scene bad = scene;
        change(bad);
        try {
            p2e::cook(project, bad);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    CHECK(rejected([](p2e::Scene& s) { s.entities[0].script->behaviour.clear(); }));
    CHECK(rejected([](p2e::Scene& s) { s.entities[0].script->target = 12345; }));
    CHECK(rejected([](p2e::Scene& s) { s.entities[1].keyframes = p2e::KeyframeAnimation{true, true, {{0}}}; }));
    CHECK(rejected([](p2e::Scene& s) { s.entities[7].keyframes->keys[0].time = 0.5f; }));
    CHECK(rejected([](p2e::Scene& s) { s.entities[7].keyframes->keys.push_back({0.5f}); }));
    CHECK(rejected([](p2e::Scene& s) { s.fade = 60; }));

    fuzz(cooked.pak, 20000, table, tableSize);
}

} // namespace play

void gameplayTests(const fs::path& dir) { play::run(dir); }
