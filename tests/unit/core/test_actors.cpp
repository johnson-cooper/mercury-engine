#include <limits>

#include "../support/state.hpp"
#include "areas.hpp"
#include "harness.hpp"
#include "p2e/actors.h"
#include "store.hpp"

namespace {

constexpr p2e::Id secondId = 0x12345678abcdef01ull;
constexpr float dt = 1.0f / 60.0f;
static_assert(P2E_ACTOR_SLOTS == 4);

const P2eBehaviour observer = {
    "observe", nullptr,
    [](P2eWorld* w, P2eScript* self, float) {
        CHECK(self->entity == p2e_player(w));
        p2e_set_var(w, 0, static_cast<int>(p2e_input(w)->buttons));
        p2e_set_var(w, 1, static_cast<int>(p2e_pressed(w)));
        p2e_set_var(w, 2, p2e_var(w, 2) + 1);
        if (p2e_pressed(w) & P2E_PAD_SQUARE) p2e_request_save(w, 1);
    },
    nullptr, nullptr, nullptr};

struct Game {
    P2eWorld w{};
    P2eGame game{};
    P2eActorSet actors{};
    std::vector<Block> arena;

    explicit Game(const P2ePak& pak, int fill = 0)
    {
        arena.resize(p2e_pak_world_memory(&pak) / sizeof(Block));
        std::memset(arena.data(), fill, arena.size() * sizeof(Block));
        std::memset(&actors, fill, sizeof actors);
        start(pak, pak.header->startup_scene);
    }

    void start(const P2ePak& pak, uint32_t scene)
    {
        const auto bytes = p2e_world_memory(&pak, scene);
        CHECK(bytes <= arena.size() * sizeof(Block));
        CHECK(p2e_world_init(&w, &pak, scene, arena.data(), bytes - 1) == P2E_ERR_MEMORY);
        CHECK(p2e_world_init(&w, &pak, scene, arena.data(), bytes) == P2E_OK);
        CHECK(p2e_world_bind(&w, &observer, 1, &game) == 0);
    }

    void bind() { CHECK(p2e_actors_bind(&actors, &w, secondId) == P2E_OK); }
    float* pos(unsigned slot) { return w.entities[actors.slots[slot].entity].position; }
    void step(uint32_t primary = 0, uint32_t secondary = 0)
    {
        P2eActorCommand cmds[2]{};
        cmds[0].tick = cmds[1].tick = actors.tick;
        cmds[0].input.buttons = primary;
        cmds[1].slot = 1;
        cmds[1].input.buttons = secondary;
        CHECK(p2e_actors_step(&actors, &w, cmds, 2) == P2E_OK);
    }

    State captureAll() const
    {
        State s;
        capture(s, w);
        s.put(w.input);
        s.put(game.request);
        s.put(game.slot);
        s.put(game.save_cooldown);
        s.put(actors.tick);
        s.put(actors.scene_id);
        for (const auto& slot : actors.slots) {
            s.put(slot.entity_id);
            s.put(slot.entity);
            s.put(slot.input);
            s.put(slot.pressed);
        }
        const auto& p = actors.others[0];
        s.put(p.velocity);
        s.put(p.spawn);
        s.put(p.coyote);
        s.put(p.jump_buffer);
        s.put(p.animation_time);
        s.put(p.clip);
        s.put(p.grounded);
        s.put(p.facing_left);
        return s;
    }
};

void bindings(const P2ePak& pak, const p2e::Scene& scene)
{
    Game g(pak), other(pak);
    auto& a = g.actors;
    CHECK(p2e_actors_step(&a, &g.w, nullptr, 0) == P2E_ERR_FORMAT);
    g.bind();
    CHECK(a.scene_id == pak.entries[g.w.scene_entry].asset_id);
    CHECK(a.slots[0].entity == p2e_player(&g.w));
    CHECK(a.slots[0].entity_id == p2e_pak_entity_id(&pak, g.w.scene_entry, p2e_player(&g.w)));
    CHECK(a.slots[1].entity == p2e_pak_entity_index(&pak, g.w.scene_entry, secondId));
    CHECK(a.slots[1].entity_id == secondId);
    CHECK(p2e_actors_step(&a, &other.w, nullptr, 0) == P2E_ERR_FORMAT);

    const auto before = g.captureAll();
    for (const auto& e : scene.entities) {
        if (e.id != secondId) CHECK(p2e_actors_bind(&a, &g.w, e.id) == P2E_ERR_FORMAT);
    }
    CHECK(p2e_actors_bind(&a, &g.w, 0) == P2E_ERR_FORMAT);
    CHECK(p2e_actors_bind(&a, &g.w, secondId ^ (1ull << 63)) == P2E_ERR_FORMAT);
    CHECK(g.captureAll().bytes == before.bytes);

    // Identical world, scene, arena and tick number are still a new lifetime.
    g.start(pak, g.w.scene_entry);
    CHECK(p2e_actors_step(&a, &g.w, nullptr, 0) == P2E_ERR_FORMAT);
    g.bind();
    g.step(P2E_PAD_CROSS, P2E_PAD_SQUARE);
    CHECK(!a.slots[0].pressed && !a.slots[1].pressed && g.game.var[1] == 0);
    g.step();
    g.pos(0)[0] = 62 * 32 + 16;
    g.pos(0)[1] = 11 * 32 - 15;
    g.step();
    CHECK(g.w.next_scene != P2E_NONE && g.w.next_scene != g.w.scene_entry);
    CHECK(p2e_actors_step(&a, &g.w, nullptr, 0) == P2E_ERR_FORMAT);
    g.start(pak, g.w.next_scene);
    CHECK(p2e_actors_step(&a, &g.w, nullptr, 0) == P2E_ERR_FORMAT);
    CHECK(p2e_actors_bind(&a, &g.w, secondId) == P2E_ERR_FORMAT);
    g.start(pak, pak.header->startup_scene);
    g.bind();
    CHECK(!a.tick && !a.others[0].grounded);
    g.step(P2E_PAD_SQUARE, P2E_PAD_CROSS);
    CHECK(!a.slots[0].pressed && !a.slots[1].pressed && !g.game.request);
}

void commands(const P2ePak& pak)
{
    Game g(pak);
    g.bind();
    auto& a = g.actors;
    g.step();
    P2eActorCommand primary{a.tick, 0, {P2E_PAD_LEFT, 0, 0, 0, 0}};
    P2eActorCommand secondary{a.tick, 1, {P2E_PAD_RIGHT, 0, 0, 0, 0}};
    const auto before = g.captureAll();
    const auto reject = [&](P2eActorCommand bad) {
        P2eActorCommand cmds[]{primary, bad};
        CHECK(p2e_actors_step(&a, &g.w, cmds, 2) == P2E_ERR_FORMAT);
        CHECK(g.captureAll().bytes == before.bytes);
    };
    CHECK(p2e_actors_step(&a, &g.w, nullptr, 1) == P2E_ERR_FORMAT);
    CHECK(p2e_actors_step(&a, &g.w, &primary, 3) == P2E_ERR_LIMIT);
    // A 2D game stays at two.
    CHECK(a.count == 2 && p2e_actors_add(&a, &g.w, secondId) == P2E_ERR_FORMAT && a.count == 2);
    CHECK(g.captureAll().bytes == before.bytes);
    reject({a.tick, 0, secondary.input});
    reject({a.tick, 2, {}});
    reject({a.tick, UINT32_MAX, {}});
    reject({a.tick - 1, 1, {}});
    reject({a.tick + 1, 1, {}});
    auto bad = secondary;
    for (auto axis : {&P2eInput::left_x, &P2eInput::left_y, &P2eInput::right_x, &P2eInput::right_y}) {
        for (float value : {-1.1f, 1.1f, std::numeric_limits<float>::quiet_NaN()}) {
            bad = secondary;
            bad.input.*axis = value;
            reject(bad);
        }
    }
    bad.input = {UINT32_MAX, 0, 0, 0, 0};
    reject(bad);

    CHECK(p2e_actors_step(&a, &g.w, &secondary, 1) == P2E_OK);
    CHECK(g.w.player.velocity[0] == 0 && a.others[0].velocity[0] > 0);
    CHECK(a.slots[1].pressed == P2E_PAD_RIGHT && !g.w.input.buttons);
    primary.tick = a.tick;
    CHECK(p2e_actors_step(&a, &g.w, &primary, 1) == P2E_OK);
    CHECK(g.w.player.velocity[0] < 0 && a.others[0].velocity[0] == 0);
    CHECK(!a.slots[1].input.buttons && !a.slots[1].pressed);
    CHECK(p2e_actors_step(&a, &g.w, nullptr, 0) == P2E_OK);
    CHECK(!g.w.input.buttons && !a.slots[0].input.buttons && !a.slots[1].input.buttons);
    g.step(P2E_PAD_LEFT, P2E_PAD_RIGHT);
    CHECK(a.slots[0].pressed == P2E_PAD_LEFT && a.slots[1].pressed == P2E_PAD_RIGHT);
    const P2eActorCommand limits{a.tick, 1, {0, -1, 1, -1, 1}};
    CHECK(p2e_actors_step(&a, &g.w, &limits, 1) == P2E_OK);
}

// A world that already ran has a real button history for the primary.
void lateBind(const P2ePak& pak)
{
    for (const std::uint32_t held : {0u, P2E_PAD_SQUARE}) {
        Game g(pak);
        const P2eInput input{held, 0, 0, 0, 0};
        for (int i = 0; i < 60; i++) p2e_world_update(&g.w, dt, &input);
        g.bind();
        g.step(P2E_PAD_CROSS | P2E_PAD_SQUARE, P2E_PAD_CROSS);
        const std::uint32_t expected = (P2E_PAD_CROSS | P2E_PAD_SQUARE) & ~held;
        CHECK(g.actors.slots[0].pressed == expected && g.game.var[1] == static_cast<int>(expected));
        CHECK(g.w.player.velocity[1] < 0);
        CHECK(!g.actors.slots[1].pressed && g.actors.others[0].velocity[1] >= 0);
    }
}

// No scripts here: they would recompute the matrices and hide a missing pass.
void absent(const P2ePak& pak)
{
    {
        Game g(pak);
        CHECK(!g.w.scene->section[P2E_SEC_SCRIPT].count);
        g.bind();
        for (int i = 0; i < 60; i++) g.step();
        p2e_despawn(&g.w, g.actors.slots[1].entity);
        const float x = g.pos(1)[0], y = g.pos(1)[1];
        g.step(0, P2E_PAD_RIGHT | P2E_PAD_CROSS);
        CHECK(g.pos(1)[0] == x && g.pos(1)[1] == y);
        CHECK(g.actors.slots[1].pressed == (P2E_PAD_RIGHT | P2E_PAD_CROSS));
    }
    {
        Game g(pak);
        g.bind();
        for (int i = 0; i < 60; i++) g.step();
        const auto primary = g.actors.slots[0].entity, second = g.actors.slots[1].entity;
        p2e_despawn(&g.w, primary);
        const float still = g.pos(0)[0], x = g.pos(1)[0];
        g.step(P2E_PAD_RIGHT, P2E_PAD_RIGHT);
        CHECK(g.pos(0)[0] == still && g.pos(1)[0] > x);
        CHECK(g.w.matrices[second].m[12] == g.pos(1)[0] && g.w.matrices[second].m[13] == g.pos(1)[1]);
        CHECK(p2e_actors_bind(&g.actors, &g.w, secondId) == P2E_ERR_FORMAT);
    }
    {
        Game g(pak);
        p2e_load_scene(&g.w, P2E_NONE);
        CHECK(g.w.next_scene != P2E_NONE);
        const auto history = g.w.previous_buttons;
        CHECK(p2e_actors_bind(&g.actors, &g.w, secondId) == P2E_ERR_FORMAT);
        CHECK(!g.actors.world && g.w.previous_buttons == history);
    }
}

// One entity per rule: each is an accepted entity plus only the thing the rule
// refuses. Binding reads the authored pose, so no step is needed.
void eligibility(p2e::Project project, p2e::Scene scene)
{
    project.features = p2e::kAllFeatures; // camera, mesh and collider need 3D
    for (auto& e : scene.entities) e.cameraFollow.reset();
    const auto playerSprite =
        std::find_if(scene.entities.begin(), scene.entities.end(), [](const auto& e) { return !!e.player; })->sprite;

    struct Case {
        const char* rule;
        p2e::Id id;
        P2eResult expected;
    };
    std::vector<Case> cases;
    const auto add = [&](const char* rule, p2e::Entity e, P2eResult expected = P2E_ERR_FORMAT) {
        e.id = p2e::newId();
        e.name = rule;
        cases.push_back({rule, e.id, expected});
        scene.entities.push_back(e);
        return e.id;
    };
    p2e::Entity flat; // bare 2D transform
    flat.transform2d = p2e::Transform2D{{160, 337}};
    p2e::Entity drawn = flat; // with a world sprite
    drawn.sprite = playerSprite;
    p2e::Entity solid; // bare transform on the canvas plane, for 3D components
    solid.transform3d.emplace().position = {160, 337, 0};

    add("bare 2D", flat, P2E_OK);
    add("world sprite", drawn, P2E_OK);
    add("bare 3D on the plane", solid, P2E_OK);
    auto e = solid;
    e.transform3d->position[2] = 1;
    add("depth", e);
    e = solid;
    e.transform3d->scale[2] = 2;
    add("depth scale", e);
    e = solid;
    e.transform3d->rotation[0] = 10;
    add("pitch", e);
    e = solid;
    e.transform3d->rotation[1] = 10;
    add("yaw", e);
    e = solid;
    e.camera.emplace();
    add("camera", e);
    e = solid;
    e.mesh.emplace();
    add("mesh", e);
    // Only a moving collider reaches the runtime, and whatever moves it has its
    // own rule. So cook one on a spinning carrier and hand it to a bare entity.
    const auto holder = add("collider", solid);
    e = solid;
    e.id = p2e::newId();
    e.collider.emplace().box = true;
    e.spin.emplace();
    const auto carrier = e.id;
    scene.entities.push_back(e);
    e = drawn;
    e.script.emplace().behaviour = "observe";
    add("script", e);
    e = drawn;
    e.cameraFollow.emplace();
    add("camera follow", e);
    e = drawn;
    e.sprite->screen = true;
    add("screen-space sprite", e);
    e = drawn;
    e.mover.emplace();
    add("mover", e);
    e = drawn;
    e.spin.emplace();
    add("spin", e);
    e = drawn;
    e.keyframes.emplace().keys.emplace_back();
    add("keyframes", e);
    e = flat;
    e.tilemap.emplace();
    add("tilemap", e);
    e = drawn;
    e.trigger.emplace();
    add("trigger", e);
    e = drawn;
    e.text.emplace();
    add("text", e);
    e = drawn;
    e.enabled = false;
    add("disabled", e);
    e = drawn;
    e.parent = add("has a child", drawn);
    add("has a parent", e);

    const auto cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty());
    const auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    if (!pak.header) return;
    const auto entry = pak.header->startup_scene;
    const auto* header = static_cast<const P2eSceneHeader*>(p2e_pak_blob(&pak, entry));
    CHECK(header->section[P2E_SEC_COLLIDER].count == 1);
    if (header->section[P2E_SEC_COLLIDER].count != 1) return;
    auto* box = reinterpret_cast<P2eCollider*>(const_cast<std::uint8_t*>(
        reinterpret_cast<const std::uint8_t*>(header) + header->section[P2E_SEC_COLLIDER].offset));
    CHECK(box->entity == p2e_pak_entity_index(&pak, entry, carrier));
    box->entity = p2e_pak_entity_index(&pak, entry, holder);
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    Game g(pak);
    for (const auto& c : cases) {
        const P2eResult got = p2e_actors_bind(&g.actors, &g.w, c.id);
        if (got != c.expected) std::printf("eligibility rule: %s\n", c.rule);
        CHECK(got == c.expected);
    }
}

void gameplay(const P2ePak& pak)
{
    Game g(pak);
    g.bind();
    auto& a = g.actors;
    for (int i = 0; i < 60; i++) g.step();
    CHECK(g.w.player.grounded && a.others[0].grounded && g.pos(1)[1] == 369);
    g.step(P2E_PAD_RIGHT, P2E_PAD_LEFT | P2E_PAD_CROSS | P2E_PAD_SQUARE);
    CHECK(g.pos(0)[0] > 80 && g.pos(1)[0] < 160 && g.w.player.grounded && !a.others[0].grounded);
    CHECK(g.game.var[0] == P2E_PAD_RIGHT && g.game.var[1] == P2E_PAD_RIGHT);
    CHECK(!g.game.request && !g.w.sound_count);
    g.step(P2E_PAD_RIGHT | P2E_PAD_CROSS | P2E_PAD_SQUARE, P2E_PAD_CROSS);
    CHECK(a.slots[0].pressed == (P2E_PAD_CROSS | P2E_PAD_SQUARE) && !a.slots[1].pressed);
    CHECK(g.game.var[1] == static_cast<int>(a.slots[0].pressed) && !g.w.player.grounded && g.w.sound_count == 1);
    CHECK(g.game.request == P2E_REQUEST_SAVE && g.game.slot == 1);
    play::Store store;
    auto storage = store.storage();
    p2e_save_service(&g.w, &storage);
    CHECK(g.game.status == P2E_SAVE_OK && store.writes == 1);
    for (int i = 0; i < 65; i++) g.step();
    CHECK(g.w.player.grounded && a.others[0].grounded && g.game.var[2] == 127);

    g.w.sound_count = 0;
    g.pos(1)[0] = 7 * 32 + 16;
    g.pos(1)[1] = 10 * 32 + 16;
    g.step();
    CHECK(!g.w.collected && !g.w.sound_count);
    g.pos(1)[0] = 21 * 32;
    g.pos(1)[1] = 369;
    for (int i = 0; i < 30; i++) g.step(0, P2E_PAD_RIGHT);
    CHECK(g.pos(1)[0] == 22 * 32 - 10 && !a.others[0].velocity[0] && g.w.camera[0] == 0);
    g.pos(0)[0] = 7 * 32 + 16;
    g.pos(0)[1] = 10 * 32 + 16;
    g.step();
    CHECK(g.w.collected == 1 && g.w.sound_count == 1);
    g.pos(0)[0] = 40 * 32;
    g.pos(0)[1] = 120; // clear of the pair of coins above the plank
    p2e_checkpoint(&g.w);
    g.pos(1)[0] = 11 * 32 + 16;
    g.pos(1)[1] = 13 * 32;
    g.step();
    CHECK(g.pos(1)[0] == 160 && g.pos(1)[1] == a.others[0].spawn[1]);
    CHECK(g.w.camera[0] == 40 * 32 - 320 && g.w.sound_count == 1);
    g.pos(0)[0] = 32;
    p2e_hurt_player(&g.w);
    CHECK(g.pos(0)[0] == 40 * 32 && g.pos(0)[1] == 120 && g.pos(1)[0] == 160 && g.w.sound_count == 2);
}

void replay(const P2ePak& pak)
{
    Game a(pak), b(pak, 0xa5), legacy(pak);
    a.bind();
    b.bind();
    for (uint32_t tick = 0; tick < 1024; tick++) {
        P2eActorCommand cmds[2]{{tick, 0, {}}, {tick, 1, {}}};
        cmds[0].input.left_x = tick % 80 < 40 ? 0.5f : -0.5f;
        cmds[1].input.left_x = tick % 64 < 32 ? -0.75f : 0.75f;
        if (tick % 90 < 20) cmds[0].input.buttons = P2E_PAD_CROSS;
        if (tick % 65 < 7) cmds[1].input.buttons = P2E_PAD_CROSS;
        p2e_world_update(&legacy.w, dt, &cmds[0].input);
        CHECK(p2e_actors_step(&a.actors, &a.w, cmds, 2) == P2E_OK);
        std::swap(cmds[0], cmds[1]);
        CHECK(p2e_actors_step(&b.actors, &b.w, cmds, 2) == P2E_OK);
        CHECK(a.actors.tick == tick + 1 && a.captureAll().bytes == b.captureAll().bytes);
        // Apart from the second body, compare the entire legacy simulation.
        const auto second = a.actors.slots[1].entity;
        legacy.w.entities[second] = a.w.entities[second];
        legacy.w.matrices[second] = a.w.matrices[second];
        CHECK(stateHash(a.w) == stateHash(legacy.w));
        CHECK(a.pos(1)[0] == a.w.matrices[second].m[12] && a.pos(1)[1] == a.w.matrices[second].m[13]);
        if (tick == 0) CHECK(a.pos(0)[0] > 80 && a.pos(1)[0] < 160);
        a.w.sound_count = b.w.sound_count = legacy.w.sound_count = 0;
    }
}

} // namespace

void actorTests(const fs::path& dir)
{
    const auto project = p2e::createPlatformerProject(dir, "Actors");
    auto scene = p2e::loadScene(project);
    const auto original = scene;
    auto& player = *std::find_if(scene.entities.begin(), scene.entities.end(), [](const auto& e) { return !!e.player; });
    const auto playerId = player.id;
    p2e::Entity second;
    second.name = "Second";
    second.id = secondId;
    second.transform2d = p2e::Transform2D{{160, 337}};
    second.sprite = player.sprite;
    auto unscripted = original;
    unscripted.entities.push_back(second);
    player.script.emplace().behaviour = "observe";
    scene.entities.push_back(second);
    second.id = p2e::newId();
    second.enabled = false;
    scene.entities.push_back(second);
    second.id = p2e::newId();
    second.enabled = true;
    second.parent = scene.entities.front().id;
    scene.entities.push_back(second);
    p2e::Entity offPlane;
    offPlane.name = "Off plane";
    offPlane.id = p2e::newId();
    offPlane.transform3d.emplace().position[2] = 1;
    scene.entities.push_back(offPlane);

    const auto cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty());
    const auto data = aligned(cooked.pak);
    P2ePak pak{};
    CHECK(p2e_pak_open(&pak, data.data(), cooked.pak.size()) == P2E_OK);
    if (!pak.header) return;
    std::printf("actor set %zu, command %zu, world %zu, arena %zu bytes\n",
                sizeof(P2eActorSet), sizeof(P2eActorCommand), sizeof(P2eWorld), p2e_pak_world_memory(&pak));
    bindings(pak, scene);
    commands(pak);
    gameplay(pak);
    replay(pak);
    lateBind(pak);
    eligibility(project, original);
    const auto quiet = p2e::cook(project, unscripted);
    CHECK(quiet.blockers.empty());
    const auto quietData = aligned(quiet.pak);
    P2ePak quietPak{};
    CHECK(p2e_pak_open(&quietPak, quietData.data(), quiet.pak.size()) == P2E_OK);
    if (quietPak.header) absent(quietPak);

    // The same slots with top-down control. Fade-out freezes both bodies
    // and script updates, but accepts each tick through the transition.
    auto& authored = *scene.find(playerId);
    authored.player->topDown = true;
    scene.fade = 2 * dt;
    const auto flat = p2e::cook(project, scene);
    const auto flatData = aligned(flat.pak);
    CHECK(p2e_pak_open(&pak, flatData.data(), flat.pak.size()) == P2E_OK);
    Game g(pak);
    g.bind();
    g.step(P2E_PAD_UP, P2E_PAD_DOWN);
    CHECK(g.pos(0)[1] < 337 && g.pos(1)[1] > 337);
    g.step(); // complete the entry fade before requesting a full fade-out
    CHECK(g.w.fade == 0);
    const float y = g.pos(1)[1];
    p2e_load_scene(&g.w, P2E_NONE);
    g.step(P2E_PAD_LEFT, P2E_PAD_DOWN);
    CHECK(g.w.next_scene == P2E_NONE && g.w.pending_scene == g.w.scene_entry);
    g.step(P2E_PAD_LEFT, P2E_PAD_DOWN);
    CHECK(g.w.next_scene == g.w.scene_entry && g.actors.tick == 4);
    CHECK(g.game.var[2] == 2 && g.pos(1)[1] == y && g.pos(0)[0] == 80);
    CHECK(!g.actors.slots[0].pressed && !g.actors.slots[1].pressed);

    authored.player.reset();
    const auto empty = p2e::cook(project, scene);
    const auto emptyData = aligned(empty.pak);
    P2ePak noPlayer{};
    CHECK(p2e_pak_open(&noPlayer, emptyData.data(), empty.pak.size()) == P2E_OK);
    Game unbound(noPlayer);
    CHECK(p2e_actors_bind(&unbound.actors, &unbound.w, secondId) == P2E_ERR_FORMAT);
}
