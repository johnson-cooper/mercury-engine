#include <cstring>

#include <nlohmann/json.hpp>

#include "store.hpp"
#include "areas.hpp"
#include "harness.hpp"

// The dialogue fixture's script and replay, shared with tests/emulator/dialogue.c.
#include "../../fixtures/dialogue/replay.h"
#define p2e_behaviours dialogue_behaviours
#define p2e_behaviour_count dialogue_behaviour_count
#include "../../fixtures/dialogue/project/scripts/keeper.c"
#undef p2e_behaviour_count
#undef p2e_behaviours

// --- Gameplay -----------------------------------------------------------------
namespace play {

enum { Starts, Updates, Ticks, Entered, Left, Pings, Destroyed, BulletStarts, Spawned, Refused, Stale, SaveResult };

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
         if (e->name == P2E_EVENT_SAVED) p2e_set_var(w, SaveResult, e->value);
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

using SaveBytes = std::vector<std::uint8_t>;

// Recompute CRC after directed mutations so each test reaches the parser.
static void seal(SaveBytes& bytes)
{
    std::fill_n(bytes.begin() + 28, 4, std::uint8_t{0});
    std::uint32_t crc = 0xffffffffu;
    for (auto b : bytes) {
        crc ^= b;
        for (int i = 0; i < 8; ++i) crc = (crc & 1 ? 0xedb88320u : 0u) ^ (crc >> 1);
    }
    for (unsigned i = 0; i < 4; ++i) bytes[28 + i] = static_cast<std::uint8_t>(~crc >> (8 * i));
}

static void saveSchema()
{
    // Same IDs, values and v1 CRC as the pre-migration Crystal Run 2 card.
    P2ePakHeader header{};
    header.game_id = 0x4a0b5177;
    header.asset_count = 2;
    P2ePakEntry entries[2]{};
    entries[0].type = entries[1].type = P2E_ASSET_SCENE;
    entries[1].asset_id = 0xcc0a9066b6021a5cULL;
    P2ePak pak{};
    pak.header = &header;
    pak.entries = entries;
    P2eGame game{};
    P2eWorld world{};
    world.pak = &pak;
    world.scene_entry = 1;
    world.game = &game;
    Store store;
    auto storage = store.storage();
    auto& a = store.files["slot1a.sav"];
    std::uint32_t at = P2E_NONE;
    const auto load = [&] { return p2e_load_slot(&storage, &pak, 1, &game, &at); };
    const auto save = [&] { return p2e_save_slot(&storage, &world, 1); };

    P2eSaveFile file{};
    file.magic = P2E_SAVE_MAGIC;
    file.version = P2E_SAVE_VERSION;
    file.game_id = header.game_id;
    file.sequence = 1;
    file.scene_id = entries[1].asset_id;
    file.var_count = 64;
    file.var[0] = 37;
    file.var[63] = -9;
    file.checksum = 0x86ff1435;
    CHECK(sizeof file == 288 && p2e_save_checksum(&file) == file.checksum);
    CHECK(p2e_save_valid(&file, sizeof file, header.game_id));
    CHECK(!p2e_save_valid(&file, sizeof file, header.game_id + 1));
    CHECK(!p2e_save_valid(&file, sizeof file - 1, header.game_id));
    a.resize(sizeof file);
    std::memcpy(a.data(), &file, sizeof file);
    const auto legacy = a;
    CHECK(load() == P2E_SAVE_OK && at == 1 && !std::memcmp(game.var, file.var, sizeof file.var));
    game.var[0] = INT32_MIN;
    game.var[63] = INT32_MAX;
    store.keep = 144;
    CHECK(save() == P2E_SAVE_IO_ERROR && a == legacy);
    auto& b = store.files["slot1b.sav"];
    CHECK(b.size() == 144);
    store.keep = -1;
    CHECK(save() == P2E_SAVE_OK && a == legacy && b.size() == 292);
    CHECK(b[4] == P2E_SAVE_SCHEMA_VERSION && b[12] == 2 && b[24] == 4 && b[25] == 1 && b[32] == 1 && b[34] == 0 && b[35] == 1);
    {
        auto sealed = b; // the schema byte is covered, so compare with the test's own bitwise zlib CRC
        seal(sealed);
        CHECK(std::equal(b.begin() + 28, b.begin() + 32, sealed.begin() + 28));
    }
    const auto current = b;
    game = {};
    CHECK(load() == P2E_SAVE_OK && at == 1 && game.var[0] == INT32_MIN && game.var[63] == INT32_MAX);
    entries[1].type = P2E_ASSET_MESH;
    CHECK(load() == P2E_SAVE_OK && at == 0 && game.var[0] == INT32_MIN);
    entries[1].type = P2E_ASSET_SCENE;

    // Newer v1 beats older v2. Incrementing UINT32_MAX wraps to zero.
    std::fill_n(a.begin() + 12, 4, std::uint8_t{255});
    seal(a);
    std::fill_n(b.begin() + 12, 4, std::uint8_t{254});
    seal(b);
    CHECK(load() == P2E_SAVE_OK && game.var[0] == 37);
    game.var[0] = 99;
    CHECK(save() == P2E_SAVE_OK && a[4] == 1 && b[4] == P2E_SAVE_SCHEMA_VERSION);
    CHECK(std::all_of(b.begin() + 12, b.begin() + 16, [](auto v) { return v == 0; }));
    CHECK(load() == P2E_SAVE_OK && game.var[0] == 99);
    std::swap(a, b);
    CHECK(load() == P2E_SAVE_OK && game.var[0] == 99);
    CHECK(save() == P2E_SAVE_OK && b[12] == 1);
    a = legacy;
    CHECK(load() == P2E_SAVE_OK && game.var[0] == 37); // equal sequence prefers A
    CHECK(save() == P2E_SAVE_OK && a == legacy && b[12] == 2);
    // Exactly half the range apart, neither is newer: A again.
    b = current;
    std::fill_n(b.begin() + 12, 4, std::uint8_t{0});
    b[12] = 1;
    b[15] = 0x80; // A holds sequence 1
    seal(b);
    CHECK(load() == P2E_SAVE_OK && game.var[0] == 37);

    // Schema 2 still skips unknown records.
    b = current;
    b[4] = 2;
    b.insert(b.begin() + 32, {9, 0, 2, 0, 0xaa, 0xbb});
    b[24] = static_cast<std::uint8_t>(b.size() - 32);
    seal(b);
    CHECK(load() == P2E_SAVE_OK && game.var[0] == INT32_MIN && game.var[63] == INT32_MAX);

    // One well-formed extension up to the cap. Appending one byte must be observable.
    b = current;
    b[4] = 2;
    b.insert(b.end(), {7, 0, 216, 6});
    b.resize(2048);
    b[24] = 224; // payload = 0x07e0
    b[25] = 7;
    seal(b);
    CHECK(load() == P2E_SAVE_OK && game.var[0] == INT32_MIN);
    b.push_back(0);
    CHECK(load() == P2E_SAVE_OK && game.var[0] == 37);
    b.resize(P2E_SAVE_READ_BYTES);
    b[4] = P2E_SAVE_SCHEMA_VERSION + 1; // recognizable even if larger than this reader or with a different CRC
    const auto future = b;
    const int writes = store.writes;
    CHECK(save() == P2E_SAVE_IO_ERROR && store.writes == writes && b == future && a == legacy);
    CHECK(load() == P2E_SAVE_OK && game.var[0] == 37);
    a = future;
    b.clear();
    CHECK(save() == P2E_SAVE_IO_ERROR && store.writes == writes && a == future);

    const auto rejected = [&] {
        at = 42;
        game.var[0] = 123;
        const auto before = game;
        CHECK(load() == P2E_SAVE_CORRUPT && at == 42 && !std::memcmp(&game, &before, sizeof game));
    };
    rejected();
    a = current;
    a[4] = P2E_SAVE_SCHEMA_VERSION + 1;
    seal(a);
    rejected();
    a = legacy;
    a[24] = 63;
    seal(a);
    rejected();
    a = legacy;
    a.push_back(0);
    seal(a);
    rejected();
    for (std::size_t n = 1; n < current.size(); ++n) {
        a.assign(current.begin(), current.begin() + n);
        rejected();
    }
    for (std::size_t i = 0; i < current.size(); ++i) {
        a = current;
        a[i] ^= 1;
        rejected();
    }
    for (int offset : {0, 8, 24, 27, 32, 34, 35}) {
        a = current;
        a[offset] ^= 1; // magic, game, payload, missing variables or wrong record length
        seal(a);
        rejected();
    }
    for (const SaveBytes& tail : {SaveBytes{1, 0, 0, 0}, SaveBytes{2}, SaveBytes{2, 0, 255, 255}}) {
        a = current;
        a.insert(a.end(), tail.begin(), tail.end());
        a[24] = static_cast<std::uint8_t>(a.size() - 32);
        seal(a);
        rejected();
    }

    // A read failure is not permission to overwrite a possibly newer copy.
    a = legacy;
    b = current;
    storage.read = [](void* ctx, const char* name, void* data, int capacity) {
        if (name[5] == 'b') return -P2E_SAVE_IO_ERROR;
        return static_cast<Store*>(ctx)->storage().read(ctx, name, data, capacity);
    };
    CHECK(load() == P2E_SAVE_OK && game.var[0] == 37);
    CHECK(save() == P2E_SAVE_IO_ERROR && store.writes == writes && a == legacy && b == current);
    storage = store.storage();
    storage.write = [](void*, const char*, const void*, int size) { return size - 1; };
    CHECK(save() == P2E_SAVE_IO_ERROR && a == legacy && b == current);
    storage = store.storage();
    storage.write = [](void* ctx, const char* name, const void* data, int size) {
        auto* s = static_cast<Store*>(ctx);
        s->storage().write(ctx, name, data, size);
        s->files[name].push_back(0);
        return 0;
    };
    CHECK(save() == P2E_SAVE_IO_ERROR && b == current);
    CHECK(load() == P2E_SAVE_OK && game.var[0] == INT32_MIN);
    // A successful readback of the wrong (but valid, equally long) file must fail.
    storage.write = [](void* ctx, const char* name, const void*, int) {
        auto& files = static_cast<Store*>(ctx)->files;
        files[name] = files.at("slot1b.sav");
        return 0;
    };
    CHECK(save() == P2E_SAVE_IO_ERROR && a == current && b == current);
    storage = store.storage();
    storage.write = [](void* ctx, const char*, const void*, int) {
        static_cast<Store*>(ctx)->readError = P2E_SAVE_NO_DEVICE;
        return 0;
    };
    CHECK(save() == P2E_SAVE_NO_DEVICE && b == current);
}

#include "story_tests.hpp"

static void snapshotSchema(const p2e::Project& project)
{
    p2e::Scene scene;
    const auto authored = entity2d(scene, "Authored", 10, 20, "counter").id;
    const auto pooled = entity2d(scene, "Pool", 30, 40, "counter").id;
    scene.entities[0].saved = scene.entities[1].saved = true;
    scene.entities[0].savedStateVersion = scene.entities[1].savedStateVersion = 1;
    scene.entities[1].enabled = false;
    scene.entities[1].tag = "pool";

    const auto cooked = p2e::cook(project, scene);
    Run r(cooked);
    const auto index = [&](p2e::Id id) { return p2e_pak_entity_index(&r.pak, r.world.scene_entry, id); };
    const auto first = index(authored), second = index(pooled);
    CHECK(p2e_spawn(&r.world, p2e_hash("pool")) == second);
    r.steps(1);
    auto script = [](Run& run, std::uint32_t entity) -> P2eScript& {
        for (std::uint32_t i = 0; i < run.world.scene->section[P2E_SEC_SCRIPT].count; ++i)
            if (run.world.scripts[i].entity == entity) return run.world.scripts[i];
        std::abort();
    };
    p2e_position(&r.world, first)[0] = 101;
    p2e_position(&r.world, second)[1] = 202;
    p2e_rotate(&r.world, first, 1, 0.8f);
    const float savedRotation = r.world.entities[first].rotation[1];
    p2e_set_health(&r.world, first, 55);
    script(r, first).state.i[0] = 12345;
    script(r, second).state.i[15] = -54321;

    Store store, same;
    auto storage = store.storage();
    auto sameStorage = same.storage();
    CHECK(p2e_save_slot(&storage, &r.world, 0) == P2E_SAVE_OK);
    CHECK(p2e_save_slot(&sameStorage, &r.world, 0) == P2E_SAVE_OK);
    auto& bytes = store.files["slot0a.sav"];
    CHECK(bytes == same.files["slot0a.sav"] && bytes.size() == 572);
    std::uint32_t entry = P2E_NONE;
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &r.game, &entry) == P2E_SAVE_OK);
    CHECK(r.start(entry) == 0 && p2e_enabled(&r.world, second));
    CHECK(p2e_position(&r.world, first)[0] == 101 && p2e_position(&r.world, second)[1] == 202);
    CHECK(r.world.entities[first].rotation[1] == savedRotation && p2e_health(&r.world, first) == 55);
    const int starts = r.var(Starts);
    r.steps(1);
    CHECK(r.var(Starts) == starts + 2);
    CHECK(script(r, first).state.i[0] == 12345 && script(r, second).state.i[15] == -54321);

    auto changed = scene;
    changed.entities[0].savedStateVersion = 2;
    Run updated(p2e::cook(project, changed));
    CHECK(p2e_load_slot(&storage, &updated.pak, 0, &updated.game, &entry) == P2E_SAVE_STATE_VERSION);
    CHECK(updated.game.saved_scene == 0);

    bytes[292] = 7; // unknown schema-3 record with a valid CRC
    seal(bytes);
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &r.game, &entry) == P2E_SAVE_CORRUPT);
    bytes = same.files["slot0a.sav"];
    bytes[292 + 4 + 48] = 8; // unsupported motion type
    seal(bytes);
    CHECK(p2e_load_slot(&storage, &r.pak, 0, &r.game, &entry) == P2E_SAVE_CORRUPT);

    while (scene.entities.size() <= P2E_SAVE_ENTITIES + 1u) {
        entity2d(scene, "Additional snapshot", 0, 0);
        scene.entities.back().saved = true;
    }
    const auto over = p2e::cook(project, scene);
    CHECK(!over.warnings.empty());
    Run full(over);
    p2e_request_save(&full.world, 1);
    p2e_save_service(&full.world, &storage);
    CHECK(full.game.status == P2E_SAVE_CAPACITY && !store.files.count("slot1a.sav"));
    full.steps(1);
    CHECK(full.var(SaveResult) == P2E_SAVE_CAPACITY);
}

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
    saveSchema();
    snapshotSchema(project);
    storyTests();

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
