// The arena over the network (contract C14): two first-person actors in the
// shared runtime, the world snapshot's meaning, and a whole match between a
// server and two scripted clients over a lossy, delaying in-process transport.
// No sockets and no clocks but the one that times the server.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>

#include "../support/check.hpp"
#include "arena_tool.h"
#include "cook.hpp"
#include "p2e/loopback.h"
#include "p2e/netarena.h"
#include "project.hpp"

namespace fs = std::filesystem;

namespace {

// The arena script's variables.
enum { Score0 = 0, Winner = 7, Rifle0 = 8, Bolt0 = 9, Deaths0 = 10, Projectiles = 12, Arc0 = 13, Hits0 = 15,
       Health1 = 17, Ammo1 = 18, Weapon1 = 19, Rifle1 = 20, Bolt1 = 21, Deaths1 = 22, Respawns1 = 23,
       Pulse1 = 25, Hurts1 = 27, TwoPlayers = 28 };

struct Data {
    std::vector<Block> bytes;
    P2ePak pak{};
    std::vector<Block> arena() const
    {
        return std::vector<Block>((p2e_pak_world_memory(&pak) + 15) / 16);
    }
    std::uint64_t id(const P2eWorld& w, std::uint32_t entity) const
    {
        return p2e_pak_entity_id(&pak, w.scene_entry, entity);
    }
};

/* With `door`, a sliding door's box stands on the open floor between the two
 * places the shooting tests use. */
constexpr p2e::Id kDoor = 0xd00d000000000001ull;

void load(Data& data, bool door = false)
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-netarena-" + p2e::idToString(p2e::newId()));
    fs::create_directories(dir);
    const p2e::Project project = p2e::createArenaProject(dir, "Foundry Circuit");
    p2e::Scene scene = p2e::loadScene(project);
    if (door) {
        p2e::Entity e;
        e.id = kDoor;
        e.name = "Test door";
        e.transform3d.emplace();
        e.transform3d->position = {0, 1.5f, 6};
        e.collider.emplace();
        e.collider->box = true;
        e.collider->half = {0.1f, 1.5f, 0.6f};
        e.mover.emplace();
        e.mover->triggered = true; // nothing triggers it: it stays
        scene.entities.push_back(e);
    }
    const p2e::CookResult cooked = p2e::cook(project, scene);
    CHECK(cooked.blockers.empty() && cooked.warnings.empty());
    fs::remove_all(dir);
    data.bytes = aligned(cooked.pak);
    CHECK(p2e_pak_open(&data.pak, data.bytes.data(), cooked.pak.size()) == P2E_OK);
}

std::uint32_t tagged(const P2eWorld& w, const char* tag, std::uint32_t after = P2E_NONE)
{
    return p2e_find(&w, p2e_hash(tag), after);
}

/* --- Two first-person actors ---------------------------------------------- */

struct Local {
    std::vector<Block> arena;
    P2eWorld world{};
    P2eGame game{};
    P2eActorSet actors{};

    explicit Local(const Data& data) : arena(data.arena())
    {
        CHECK(p2e_world_init(&world, &data.pak, data.pak.header->startup_scene, arena.data(),
                             arena.size() * sizeof(Block)) == P2E_OK);
        CHECK(p2e_world_bind(&world, p2e_behaviours, p2e_behaviour_count, &game) == 0);
    }
    void step(P2eInput first = {}, P2eInput second = {}, int ticks = 1)
    {
        for (int i = 0; i < ticks; i++) {
            const P2eActorCommand commands[2] = {{actors.tick, 0, first}, {actors.tick, 1, second}};
            CHECK(p2e_actors_step(&actors, &world, commands, 2) == P2E_OK);
            world.sound_count = 0;
        }
    }
    const float* at(unsigned slot) const { return world.entities[p2e_actor_entity(&world, slot)].position; }
    int var(int i) const { return game.var[i]; }
};

const P2eInput kForward = {0, 0, -1, 0, 0};
const P2eInput kFire = {P2E_PAD_R1, 0, 0, 0, 0};
const P2eInput kSwap = {P2E_PAD_L1, 0, 0, 0, 0};

void actors(const Data& data)
{
    Local a(data);
    P2eWorld& w = a.world;
    const std::uint32_t player = p2e_player(&w), guest = p2e_pak_entity_index(&data.pak, w.scene_entry,
                                                                              p2e::kArenaGuestId);
    CHECK(p2e::kArenaGuestId == P2E_NETARENA_TEMPLATE_GUEST && guest != P2E_NONE);
    float eye[3], dir[3];
    CHECK(p2e_actor_count(&w) == 1 && p2e_actor_entity(&w, 0) == player && p2e_actor_entity(&w, 1) == P2E_NONE);
    CHECK(!p2e_actor_input(&w, 1)->buttons && !p2e_actor_pressed(&w, 1) && !p2e_actor_aim(&w, 1, eye, dir));
    CHECK(!p2e_enabled(&w, guest));

    // Not the player, a scripted drone, a camera without a box, or nothing.
    for (const std::uint64_t id : {data.id(w, player), data.id(w, tagged(w, "arena-bot")),
                                   data.id(w, tagged(w, "arena-spectator")), std::uint64_t{12345}})
        CHECK(p2e_actors_bind(&a.actors, &w, id) == P2E_ERR_FORMAT && !w.actors && !p2e_enabled(&w, guest));
    CHECK(p2e_actors_add(&a.actors, &w, p2e::kArenaThirdId) == P2E_ERR_FORMAT); // before a bind
    CHECK(p2e_actors_bind(&a.actors, &w, p2e::kArenaGuestId) == P2E_OK);
    {
        // Up to four: the third and fourth are added one at a time.
        Local four(data);
        P2eWorld& q = four.world;
        CHECK(p2e_actors_bind(&four.actors, &q, p2e::kArenaGuestId) == P2E_OK);
        CHECK(p2e_actors_add(&four.actors, &q, p2e::kArenaGuestId) == P2E_ERR_FORMAT); // already bound
        CHECK(p2e_actors_add(&four.actors, &q, four.actors.slots[0].entity_id) == P2E_ERR_FORMAT);
        CHECK(p2e_actors_add(&four.actors, &q, data.id(q, tagged(q, "arena-bot"))) == P2E_ERR_FORMAT);
        CHECK(p2e_actor_count(&q) == 2 && p2e_actor_entity(&q, 2) == P2E_NONE);
        CHECK(p2e_actors_add(&four.actors, &q, p2e::kArenaThirdId) == P2E_OK);
        CHECK(p2e_actors_add(&four.actors, &q, p2e::kArenaFourthId) == P2E_OK);
        CHECK(p2e_actors_add(&four.actors, &q, p2e::kArenaFourthId) == P2E_ERR_LIMIT);
        CHECK(p2e_actor_count(&q) == 4);
        float from[4][3];
        for (unsigned i = 0; i < 4; i++) {
            const std::uint32_t at = p2e_actor_entity(&q, i);
            CHECK(at != P2E_NONE && p2e_enabled(&q, at));
            std::copy(q.entities[at].position, q.entities[at].position + 3, from[i]);
        }
        for (int t = 0; t < 30; t++) { // only the fourth walks
            const P2eActorCommand command = {four.actors.tick, 3, kForward};
            CHECK(p2e_actors_step(&four.actors, &q, &command, 1) == P2E_OK);
            q.sound_count = 0;
        }
        for (unsigned i = 0; i < 4; i++) {
            const float* to = q.entities[p2e_actor_entity(&q, i)].position;
            const float moved = std::fabs(to[0] - from[i][0]) + std::fabs(to[2] - from[i][2]);
            CHECK(i == 3 ? moved > 1.0f : moved < 0.01f);
        }
        CHECK(four.var(TwoPlayers) == 3);
        for (std::uint32_t bot = P2E_NONE; (bot = tagged(q, "arena-bot", bot)) != P2E_NONE;)
            CHECK(!p2e_enabled(&q, bot));
    }
    CHECK(p2e_actor_count(&w) == 2 && p2e_actor_entity(&w, 1) == guest && p2e_enabled(&w, guest));
    CHECK(p2e_actor_aim(&w, 1, eye, dir) && dir[2] > 0.99f && eye[2] == -7.0f);

    // Each moves from its own input only.
    a.step();
    CHECK(a.var(TwoPlayers) == 1 && !p2e_enabled(&w, tagged(w, "arena-bot"))); // the guest takes a drone's side
    for (std::uint32_t bot = P2E_NONE; (bot = tagged(w, "arena-bot", bot)) != P2E_NONE;) p2e_despawn(&w, bot);
    const float start0[3] = {a.at(0)[0], a.at(0)[1], a.at(0)[2]};
    a.step({}, kForward, 30);
    CHECK(a.at(1)[2] > -6.0f && a.at(0)[0] == start0[0] && a.at(0)[2] == start0[2]);
    const float guestZ = a.at(1)[2];
    a.step(kForward, {}, 30);
    CHECK(a.at(0)[2] < start0[2] - 1.0f && a.at(1)[2] == guestZ);

    // Both stop at the separator in the middle, from opposite sides.
    a.step(kForward, kForward, 240);
    CHECK(a.at(1)[2] < -0.6f && a.at(1)[2] > -1.4f && a.at(0)[2] > 0.6f && a.at(0)[2] < 1.4f);

    // Presses are edges of each actor's own input, and a jump follows.
    const float ground = a.at(1)[1];
    a.step({}, {P2E_PAD_CROSS});
    CHECK(p2e_actor_pressed(&w, 1) == P2E_PAD_CROSS && !p2e_actor_pressed(&w, 0));
    CHECK(p2e_actor_input(&w, 1)->buttons == P2E_PAD_CROSS);
    a.step({}, {P2E_PAD_CROSS}, 5);
    CHECK(!p2e_actor_pressed(&w, 1) && a.at(1)[1] > ground + 0.2f && std::fabs(a.at(0)[1] - ground) < 0.01f);
    a.step({}, {}, 90);

    // Looking is per actor too.
    float before0[3], before1[3];
    p2e_actor_aim(&w, 0, eye, before0);
    p2e_actor_aim(&w, 1, eye, before1);
    a.step({}, {0, 0, 0, 1, 0}, 10);
    p2e_actor_aim(&w, 0, eye, dir);
    CHECK(dir[0] == before0[0] && dir[2] == before0[2]);
    p2e_actor_aim(&w, 1, eye, dir);
    CHECK(std::fabs(dir[0] - before1[0]) > 0.2f);

    // Face to face on open floor: each one's trigger hurts the other.
    const float left[3] = {-2.0f, 1.5f, 6.0f}, right[3] = {2.0f, 1.5f, 6.0f};
    CHECK(p2e_actor_place(&w, 0, left, -1.5707963f) && p2e_actor_place(&w, 1, right, 1.5707963f));
    CHECK(!p2e_actor_place(&w, 2, right, 0.0f));
    a.step({}, {}, 20);
    a.step(kFire);
    CHECK(p2e_health(&w, guest) == 52 && a.var(Health1) == 52 && p2e_health(&w, player) == 100);
    CHECK(a.var(Arc0) == 1 && a.var(Hits0) == 1 && a.var(Hurts1) == 1);
    a.step({}, kFire);
    CHECK(p2e_health(&w, player) == 52 && p2e_health(&w, guest) == 52);

    // Two more rifle hits and the guest is down, scored and counted.
    a.step({}, {}, 20);
    a.step(kFire);
    a.step({}, {}, 20);
    a.step(kFire);
    CHECK(p2e_health(&w, guest) == 0 && a.var(Score0) == 1 && a.var(Rifle0) == 1 && a.var(Deaths1) == 1);
    a.step();
    CHECK(!p2e_enabled(&w, guest));
    const float down[3] = {a.at(1)[0], a.at(1)[1], a.at(1)[2]};
    a.step({}, kForward, 20); // the fallen do not move
    CHECK(a.at(1)[0] == down[0] && a.at(1)[2] == down[2]);
    a.step({}, {}, 100);
    CHECK(p2e_enabled(&w, guest) && p2e_health(&w, guest) == 100 && a.var(Respawns1) == 1);

    // The guest's launcher: its own weapon, charges, projectile and damage.
    CHECK(p2e_actor_place(&w, 0, left, -1.5707963f) && p2e_actor_place(&w, 1, right, 1.5707963f));
    a.step({}, {}, 20);
    const std::uint32_t health = p2e_health(&w, player);
    a.step({}, kSwap);
    CHECK(a.var(Weapon1) == 1 && a.var(6) == 0);
    a.step({}, kFire);
    CHECK(a.var(Ammo1) == 3 && a.var(Pulse1) == 1 && a.var(Projectiles) == 1); // a respawn carries four
    a.step({}, {}, 30);
    CHECK(a.var(Projectiles) == 0 && p2e_health(&w, player) < health);

    // The charge pickup serves whoever stands at it.
    const float charge[3] = {-6.8f, 1.5f, 1.0f};
    CHECK(p2e_actor_place(&w, 1, charge, 0.0f));
    a.step({}, {}, 2);
    CHECK(a.var(Ammo1) == 7);

}

/* --- The server and a client directly ------------------------------------- */

struct Server {
    std::vector<Block> arena;
    std::unique_ptr<P2eNetArenaServer> game = std::make_unique<P2eNetArenaServer>();

    Server(const Data& data, std::uint32_t players = 2) : arena(data.arena())
    {
        const P2eNetArenaConfig config = {&data.pak, arena.data(), arena.size() * sizeof(Block),
                                          p2e::kArenaGuestId, p2e_behaviours, p2e_behaviour_count, players,
                                          {p2e::kArenaThirdId, p2e::kArenaFourthId}};
        CHECK(p2e_netarena_server_init(game.get(), &config) == P2E_OK);
        CHECK(!game->unbound_scripts);
    }
};

struct Client {
    std::vector<Block> arena;
    P2eWorld world{};
    P2eNetArenaClient game{};

    explicit Client(const Data& data) : arena(data.arena())
    {
        CHECK(p2e_netarena_client_init(&game, &world, &data.pak, arena.data(), arena.size() * sizeof(Block),
                                       p2e::kArenaGuestId, p2e_behaviours, p2e_behaviour_count) == P2E_OK);
        CHECK(p2e_netarena_client_add(&game, &world, p2e::kArenaThirdId) == P2E_OK);
        CHECK(p2e_netarena_client_add(&game, &world, p2e::kArenaFourthId) == P2E_OK);
        CHECK(p2e_netarena_client_add(&game, &world, p2e::kArenaFourthId) == P2E_ERR_LIMIT);
    }
};

void snapshots(const Data& data)
{
    std::vector<Block> arena = data.arena();
    P2eNetArenaConfig config = {&data.pak, arena.data(), arena.size() * sizeof(Block), p2e::kArenaGuestId,
                                p2e_behaviours, p2e_behaviour_count, 5};
    auto unused = std::make_unique<P2eNetArenaServer>();
    CHECK(p2e_netarena_server_init(unused.get(), &config) == P2E_ERR_LIMIT);
    config.players = 3; // and no third player's entity named
    CHECK(p2e_netarena_server_init(unused.get(), &config) == P2E_ERR_FORMAT);
    config.players = 2;
    config.guest_id = 99;
    CHECK(p2e_netarena_server_init(unused.get(), &config) == P2E_ERR_FORMAT);
    config.guest_id = p2e::kArenaGuestId;
    config.arena_size = 64;
    CHECK(p2e_netarena_server_init(unused.get(), &config) == P2E_ERR_MEMORY);
    CHECK(p2e_netarena_server_step(unused.get()) == P2E_ERR_MEMORY);

    std::uint64_t hash = 14695981039346656037ull;
    for (const char* c = "MERCURY-FPS-1"; *c; c++) hash = (hash ^ static_cast<std::uint8_t>(*c)) * 1099511628211ull;
    for (int i = 0; i < 8; i++)
        hash = (hash ^ static_cast<std::uint8_t>(data.pak.header->content_hash >> (8 * i))) * 1099511628211ull;
    CHECK(p2e_netarena_fingerprint(&data.pak) == hash && hash != p2e_netgame_fingerprint(&data.pak));

    Server s(data);
    Client c(data);
    P2eNetArenaServer& g = *s.game;
    P2eNetWorldSnapshot shot{};
    for (int i = 0; i < 40; i++) CHECK(p2e_netarena_server_step(&g) == P2E_OK);
    CHECK(p2e_netarena_server_snapshot(&g, &shot) && shot.next_tick == 40);
    CHECK(shot.count && !g.omitted_entities && g.most_entities == shot.count);
    const std::uint32_t player = p2e_player(&g.world);
    for (unsigned i = 0; i < shot.count; i++) {
        const std::uint32_t at = shot.entities[i].index;
        CHECK(at != player && at != g.guest && (!i || at > shot.entities[i - 1].index));
    }

    CHECK(p2e_netarena_client_snapshot(&c.game, &c.world, &shot, nullptr));
    CHECK(c.game.link.have_snapshot && c.game.link.next_tick == 40 && c.game.game.var[TwoPlayers] == 1);
    CHECK(arena_entity_hash(&c.world, c.game.replicated, nullptr) ==
          arena_entity_hash(&g.world, g.replicated, nullptr));
    CHECK(!p2e_netarena_client_snapshot(&c.game, &c.world, &shot, nullptr) && c.game.link.stale == 1);

    // Refused whole: another scene, or an entry it has no right to write.
    shot.next_tick = 41;
    P2eNetWorldSnapshot wrong = shot;
    wrong.scene_id ^= 1;
    CHECK(!p2e_netarena_client_snapshot(&c.game, &c.world, &wrong, nullptr));
    const std::uint32_t hud = tagged(c.world, "arena-reticle");
    for (const std::uint32_t index : {player, g.guest, hud, p2e_entity_count(&c.world)}) {
        wrong = shot;
        wrong.var[0] = 1234;
        wrong.entities[wrong.count - 1].index = static_cast<std::uint16_t>(index);
        CHECK(!p2e_netarena_client_snapshot(&c.game, &c.world, &wrong, nullptr));
        CHECK(c.game.game.var[0] != 1234);
    }
    CHECK(c.game.link.mismatched == 5 && c.game.link.next_tick == 40 && c.game.link.status == P2E_NETGAME_RUNNING);

    // A snapshot is complete by itself: what it omits is as authored again.
    const std::uint32_t bot = tagged(c.world, "arena-bot", tagged(c.world, "arena-bot"));
    float moved = c.world.entities[bot].position[0];
    wrong = shot;
    wrong.count = 0;
    CHECK(p2e_netarena_client_snapshot(&c.game, &c.world, &wrong, nullptr));
    p2e_netarena_client_authority(&c.game, &c.world); // what it says, not what is drawn yet
    const auto* authored = reinterpret_cast<const P2eEntity*>(
        reinterpret_cast<const std::uint8_t*>(c.world.scene) + c.world.scene->section[P2E_SEC_ENTITY].offset);
    CHECK(!std::memcmp(&c.world.entities[bot], &authored[bot], sizeof(P2eEntity)));
    CHECK(c.world.entities[bot].position[0] != moved);

    // A client with fewer people bound than the server has refuses the state.
    {
        std::vector<Block> small = data.arena();
        P2eWorld world{};
        P2eNetArenaClient client{};
        CHECK(p2e_netarena_client_init(&client, &world, &data.pak, small.data(), small.size() * sizeof(Block),
                                       p2e::kArenaGuestId, p2e_behaviours, p2e_behaviour_count) == P2E_OK);
        P2eNetWorldSnapshot three = shot;
        three.next_tick = 50;
        three.actor_count = 3;
        CHECK(!p2e_netarena_client_snapshot(&client, &world, &three, nullptr) && client.link.mismatched == 1);
        three.actor_count = 2;
        CHECK(p2e_netarena_client_snapshot(&client, &world, &three, nullptr));
    }

    // One person: the drones keep both other sides and no actor set exists.
    Server one(data, 1);
    for (int i = 0; i < 8; i++) CHECK(p2e_netarena_server_step(one.game.get()) == P2E_OK);
    CHECK(!one.game->world.actors && !one.game->game.var[TwoPlayers]);
    CHECK(p2e_enabled(&one.game->world, tagged(one.game->world, "arena-bot")));
    CHECK(!p2e_enabled(&one.game->world, one.game->guest));
    CHECK(p2e_netarena_server_snapshot(one.game.get(), &shot));
    Client other(data);
    CHECK(p2e_netarena_client_snapshot(&other.game, &other.world, &shot, nullptr));
    CHECK(arena_entity_hash(&other.world, other.game.replicated, nullptr) ==
          arena_entity_hash(&one.game->world, one.game->replicated, nullptr));
}

/* --- Lag compensation ------------------------------------------------------ */

/* A server with two people and no drones, commands handed to it directly. */
struct Range {
    Server server;
    P2eNetArenaServer& g;
    std::uint32_t sequence = 7;
    std::map<std::uint32_t, std::uint32_t> sent; // tick to sequence

    explicit Range(const Data& data) : server(data), g(*server.game)
    {
        p2e_netarena_server_slot(&g, 0, 1);
        p2e_netarena_server_slot(&g, 1, 2);
    }
    void tick(P2eNetInputSample first = {}, P2eNetInputSample second = {}, int lag = 0, std::uint32_t acked = 0,
              bool recognised = true)
    {
        P2eNetInput in{};
        in.newest_tick = g.tick;
        in.count = 1;
        in.view_lag = static_cast<std::uint8_t>(lag);
        in.samples[0] = first;
        P2eNetWindow ack{};
        if (acked) {
            CHECK(sent.count(acked));
            ack.valid = 1;
            ack.newest = sent[acked] + (recognised ? 0u : 1000u);
        }
        p2e_netarena_server_input(&g, 0, &in, acked ? &ack : nullptr);
        in.view_lag = 0;
        in.samples[0] = second;
        p2e_netarena_server_input(&g, 1, &in, nullptr);
        for (std::uint32_t bot = P2E_NONE; (bot = tagged(g.world, "arena-bot", bot)) != P2E_NONE;)
            p2e_despawn(&g.world, bot);
        CHECK(p2e_netarena_server_step(&g) == P2E_OK);
        if (g.tick % P2E_NETGAME_SNAPSHOT_TICKS == 0) {
            p2e_netarena_server_sent(&g, 0, sequence, g.tick);
            sent[g.tick] = sequence++;
        }
    }
    /* Put both somewhere, the rival healthy, and leave them until the move is
     * history. Returns the tick of that state, one the clients are sent. */
    std::uint32_t stage(float x0, float z0, float yaw0, float x1, float z1, float yaw1)
    {
        for (int i = 0; i < 4; i++) tick();
        const float a[3] = {x0, 1.5f, z0}, b[3] = {x1, 1.5f, z1};
        p2e_set_health(&g.world, p2e_player(&g.world), 100);
        p2e_set_health(&g.world, g.guest, 100);
        CHECK(p2e_actor_place(&g.world, 0, a, yaw0) && p2e_actor_place(&g.world, 1, b, yaw1));
        while (g.tick % P2E_NETGAME_SNAPSHOT_TICKS || g.tick < 80) tick();
        for (int i = 0; i < 40; i++) tick();
        return g.tick;
    }
    std::uint32_t face() { return stage(-2, 6, -1.5707963f, 2, 6, 1.5707963f); }
    /* One rifle command; whether it hurt the rival. */
    bool fire(int lag = 0, std::uint32_t acked = 0, bool recognised = true)
    {
        const std::uint32_t before = p2e_health(&g.world, g.guest);
        const std::uint32_t shots = g.lag.stats.shots;
        tick({P2E_PAD_R1, 0, 0, 0, 0}, {}, lag, acked, recognised);
        CHECK(g.lag.stats.shots == shots + 1u); // it did fire
        return p2e_health(&g.world, g.guest) < before;
    }
    /* The rival steps sideways, out of the line of fire. */
    void strafe(int ticks)
    {
        for (int i = 0; i < ticks; i++) tick({}, {0, 32767, 0, 0, 0});
    }
};

void compensation(const Data& data)
{
    // The claim is held to what the acknowledgement allows.
    {
        auto lag = std::make_unique<P2eLagComp>();
        p2e_lag_sent(lag.get(), 0, 5, 200);
        P2eNetInput in{};
        in.newest_tick = 220;
        P2eNetWindow ack{};
        ack.valid = 1;
        ack.newest = 5;
        const auto claim = [&](int view) {
            in.view_lag = static_cast<std::uint8_t>(view);
            return static_cast<int>(p2e_lag_claim(lag.get(), 0, &in, &ack));
        };
        CHECK(claim(0) == 0 && claim(30) == 30);
        CHECK(claim(1) == 20);                             // no later than acknowledged
        CHECK(claim(200) == 20 + (int)P2E_LAG_SLACK_TICKS); // nor long before
        in.view_lag = 30;
        CHECK(!p2e_lag_claim(lag.get(), 0, &in, nullptr) && !p2e_lag_claim(lag.get(), 1, &in, &ack));
        ack.newest = 5 + P2E_LAG_SENT; // the same place, another datagram
        CHECK(!p2e_lag_claim(lag.get(), 0, &in, &ack));
    }

    auto r = std::make_unique<Range>(data);
    std::uint32_t at = r->face();
    CHECK(r->fire()); // standing still: a hit with no rewind at all

    // The rival has stepped aside since the shooter saw it.
    at = r->face();
    r->strafe(20);
    CHECK(r->fire(20, at + 8));
    CHECK(r->g.lag.stats.most_ticks == 20 && !r->g.lag.stats.limited);
    at = r->face();
    r->strafe(20);
    CHECK(!r->fire()); // and without the claim, a miss
    at = r->face();
    r->strafe(20);
    CHECK(!r->fire(20)); // nor on the claim alone, without an acknowledgement
    at = r->face();
    r->strafe(20);
    CHECK(!r->fire(20, at + 8, false)); // nor with one the server never sent
    at = r->face();
    r->strafe(20);
    r->g.lag.off = 1;
    CHECK(!r->fire(20, at + 8));
    r->g.lag.off = 0;

    // Claiming more than the acknowledgement allows is cut back.
    at = r->face();
    r->strafe(30);
    CHECK(r->fire(30, at + 8));
    at = r->face();
    r->strafe(30);
    CHECK(!r->fire(30, at + 28)); // that client had seen tick at + 28: judged at at + 12
    // The limit.
    at = r->face();
    r->strafe(40);
    const std::uint32_t limited = r->g.lag.stats.limited;
    CHECK(!r->fire(40, at + 8));
    CHECK(r->g.lag.stats.limited == limited + 1u && r->g.lag.stats.most_ticks == P2E_LAG_LIMIT_TICKS);

    // A rival put elsewhere is not where it was any more.
    at = r->face();
    for (int i = 0; i < 8; i++) r->tick();
    const float away[3] = {2.0f, 1.5f, 3.0f};
    CHECK(p2e_actor_place(&r->g.world, 1, away, 1.5707963f));
    CHECK(!r->fire(8, at));

    // A wall between: the level's triangles stay whatever is rewound.
    at = r->stage(0, 4, 0, 0, -4, 3.14159265f);
    for (int i = 0; i < 8; i++) r->tick();
    CHECK(!r->fire(8, at));
    at = r->stage(0, 4, 0, 0, 2, 3.14159265f); // the same line without the wall
    for (int i = 0; i < 8; i++) r->tick();
    CHECK(r->fire(8, at));

    // A moving box blocks where it was when it was seen, and where it is.
    Data gated;
    load(gated, true);
    auto d = std::make_unique<Range>(gated);
    const std::uint32_t door = p2e_pak_entity_index(&gated.pak, d->g.world.scene_entry, kDoor);
    CHECK(door != P2E_NONE);
    const auto set = [&](bool closed) {
        if (closed) p2e_activate(&d->g.world, door);
        else p2e_despawn(&d->g.world, door);
        p2e_world_transforms(&d->g.world);
    };
    const auto gate = [&](bool then, bool now, int lag) {
        set(then);
        const std::uint32_t seen = d->face();
        for (int i = 0; i < 8; i++) d->tick();
        set(now);
        return d->fire(lag, lag ? seen : 0);
    };
    CHECK(gate(false, false, 8)); // open all along
    CHECK(!gate(true, true, 8));
    CHECK(!gate(true, false, 8));  // it stood between in what was seen
    CHECK(gate(true, false, 0));   // (and is gone now)
    CHECK(!gate(false, true, 8));  // it stands between now
    CHECK(!gate(false, true, 0));
    std::printf("lag compensation: %lu shots judged in the server tests, %lu rewound, at most %lu ticks\n",
                static_cast<unsigned long>(r->g.lag.stats.shots + d->g.lag.stats.shots),
                static_cast<unsigned long>(r->g.lag.stats.rewound + d->g.lag.stats.rewound),
                static_cast<unsigned long>(r->g.lag.stats.most_ticks));
}

/* --- A whole match over an impaired transport ------------------------------ */

struct Random {
    std::uint64_t x;
    std::uint32_t next()
    {
        x ^= x >> 12, x ^= x << 25, x ^= x >> 27;
        return static_cast<std::uint32_t>((x * 2685821657736338717ull) >> 32);
    }
};

struct Path {
    P2eNetQueue queue{};
    struct Flying {
        std::uint32_t due;
        std::vector<std::uint8_t> bytes;
    };
    std::vector<Flying> air;
    std::uint64_t bytes = 0; // payload offered
};

const P2eUdpEndpoint kServer = {{127, 0, 0, 1}, 7000};

struct Peer {
    std::unique_ptr<Client> client;
    P2eNetClient session{};
    Path up, down;
    ArenaHunt hunt{};
    std::uint32_t sounds = 0;
    // Where the client had itself after the command of a tick, as first predicted.
    std::map<std::uint32_t, std::array<float, 3>> predicted;
};

constexpr unsigned kLoss = 10, kDuplicate = 5, kDelay = 3, kJitter = 3; // percent, percent, ticks, ticks

struct Match {
    const Data& data;
    Random random{0x6172656e61ull};
    std::uint32_t frame = 0, lost = 0;
    unsigned loss = kLoss;
    const unsigned players;
    Server server;
    P2eNetServer session{};
    Peer peers[P2E_ACTOR_SLOTS];
    bool started = false, stepping = true, restart = false;
    /* A test's own controls in place of the hunt, and work before each step. */
    std::function<P2eNetInputSample(unsigned, Client&, unsigned)> drive;
    std::function<void()> each;
    std::uint64_t snapshotBytes = 0, snapshotCount = 0;
    std::size_t largest = 0;
    double stepTotal = 0, stepWorst = 0;
    std::uint32_t steps = 0;
    // Where the server had each player after the command of a tick, while it moved.
    std::map<std::uint32_t, std::array<float, 3>> truth[P2E_ACTOR_SLOTS];
    // How the other player was drawn: each tick on which it was walking.
    struct Smooth {
        std::array<float, 3> last{};
        bool have = false;
        std::uint32_t walking = 0, still = 0, stillLatest = 0;
        double largest = 0, away = 0, awayMost = 0;
        std::array<float, 3> latest{};
    } smooth[2];
    float walk = 0; // units a tick

    explicit Match(const Data& d, unsigned people = 2) : data(d), players(people), server(d, people)
    {
        CHECK(p2e_net_server_init(&session, players, p2e_netarena_fingerprint(&d.pak), 60, 15));
        for (unsigned i = 0; i < players; i++) {
            peers[i].client = std::make_unique<Client>(d);
            CHECK(p2e_net_client_start(&peers[i].session, &kServer, i + 1u, p2e_netarena_fingerprint(&d.pak), 0));
        }
    }
    std::uint64_t now() const { return frame * 1000ull / 60; }
    static int send(void* context, const P2eUdpEndpoint*, const std::uint8_t* bytes, std::size_t length)
    {
        CHECK(p2e_net_send(&static_cast<Path*>(context)->queue, bytes, length) == P2E_NET_OK);
        return 1;
    }
    void launch(Path& path)
    {
        std::uint8_t bytes[P2E_NET_MAX_BYTES];
        std::size_t length = 0;
        while (p2e_net_receive(&path.queue, bytes, sizeof bytes, &length) == P2E_NET_OK) {
            path.bytes += length;
            if (length > 6 && bytes[6] == P2E_NET_WORLD_SNAPSHOT) {
                snapshotBytes += length;
                snapshotCount++;
                largest = std::max(largest, length);
            }
            if (random.next() % 100 < loss) {
                lost++;
                continue;
            }
            int copies = random.next() % 100 < kDuplicate ? 2 : 1;
            while (copies--)
                path.air.push_back({frame + kDelay + random.next() % (kJitter + 1), {bytes, bytes + length}});
        }
    }
    template <class Take> void land(Path& path, Take take)
    {
        std::vector<Path::Flying> waiting;
        for (auto& f : path.air) {
            if (f.due > frame) waiting.push_back(std::move(f));
            else take(f.bytes);
        }
        path.air = std::move(waiting);
    }
    void syncSlots()
    {
        for (unsigned i = 0; i < players; i++)
            p2e_netarena_server_slot(server.game.get(), i,
                                     session.slots[i].established ? session.slots[i].session : 0);
    }
    void publish()
    {
        static P2eNetWorldSnapshot shot;
        CHECK(p2e_netarena_server_snapshot(server.game.get(), &shot));
        for (unsigned slot = 0; slot < players; slot++) {
            if (!session.slots[slot].established) continue;
            Peer& p = peers[session.slots[slot].peer.port - 7001u];
            const std::uint32_t sequence = session.slots[slot].next_sequence;
            if (p2e_net_server_send_world(&session, now(), slot, &shot, send, &p.down) == P2E_NET_SENT)
                p2e_netarena_server_sent(server.game.get(), slot, sequence, shot.next_tick);
            launch(p.down);
        }
    }
    void tick()
    {
        P2eNetArenaServer& g = *server.game;
        frame++;
        for (unsigned i = 0; i < players; i++) {
            const P2eUdpEndpoint from = {{127, 0, 0, 1}, static_cast<std::uint16_t>(7001 + i)};
            land(peers[i].up, [&](const std::vector<std::uint8_t>& d) {
                P2eNetInput in{};
                unsigned slot = 0;
                if (p2e_net_server_receive_input(&session, now(), g.tick, &from, d.data(), d.size(), send,
                                                 &peers[i].down, &slot, &in) == P2E_NET_DELIVERED) {
                    syncSlots();
                    p2e_netarena_server_input(&g, slot, &in, &session.slots[slot].input_ack);
                }
                launch(peers[i].down);
            });
        }
        p2e_net_server_expire(&session, now());
        syncSlots();
        for (unsigned i = 0; i < players; i++) {
            Peer& p = peers[i];
            Client& c = *p.client;
            if (p.session.phase == P2E_NET_ESTABLISHED)
                p2e_netarena_client_slot(&c.game, &c.world, p.session.player_slot);
            land(p.down, [&](const std::vector<std::uint8_t>& d) {
                static P2eNetWorldSnapshot shot;
                if (p2e_net_client_receive_world(&p.session, now(), &kServer, d.data(), d.size(), &shot) !=
                    P2E_NET_DELIVERED) return;
                if (!c.game.link.have_snapshot && !shot.next_tick) return;
                p2e_netarena_client_snapshot(&c.game, &c.world, &shot, &p.session.snapshot_ack);
            });
            p2e_net_client_poll(&p.session, now(), send, &p.up);
            if (p.session.phase == P2E_NET_ESTABLISHED && c.game.link.have_snapshot) {
                if (stepping) {
                    P2eNetInputSample held = drive ? drive(i, c, p.session.player_slot)
                                                   : arena_hunt(&c.world, p.session.player_slot, &p.hunt);
                    if (restart && c.game.game.var[Winner] && frame % 20u < 10u) held.buttons |= P2E_PAD_START;
                    const std::uint32_t at = c.game.link.input_tick;
                    p2e_netarena_client_send(&c.game, &c.world, &p.session, now(), &held, send, &p.up);
                    const P2ePredict& mine = c.game.predict;
                    if (mine.known && mine.active && c.game.link.input_tick == at + 1u)
                        p.predicted[at] = {mine.position[0], mine.position[1], mine.position[2]};
                }
                p2e_netarena_client_tick(&c.game, &c.world);
                p.sounds += c.world.sound_count;
                c.world.sound_count = 0;
                if (stepping && players == 2) watch(i);
            }
            launch(p.up);
        }
        if (!started) {
            unsigned joined = 0;
            for (unsigned i = 0; i < players; i++) joined += session.slots[i].established;
            started = joined == players;
        }
        if (started && stepping) {
            if (each) each();
            const auto from = std::chrono::steady_clock::now();
            const std::uint32_t applied = g.tick;
            CHECK(p2e_netarena_server_step(&g) == P2E_OK);
            for (unsigned a = 0; a < players; a++) {
                const std::uint32_t entity = p2e_actor_entity(&g.world, a);
                if (!p2e_enabled(&g.world, entity)) continue;
                const float* at = g.world.entities[entity].position;
                truth[a][applied] = {at[0], at[1], at[2]};
            }
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - from).count();
            stepTotal += us;
            stepWorst = std::max(stepWorst, us);
            steps++;
            if (p2e_netarena_server_snapshot_due(&g)) publish();
        } else if (frame % P2E_NETGAME_SNAPSHOT_TICKS == 0 && g.tick) {
            publish();
        }
    }
    void walking(const P2eNetArenaServer& g)
    {
        const auto* fps = reinterpret_cast<const P2eFpsPlayer*>(
            reinterpret_cast<const std::uint8_t*>(g.world.scene) + g.world.scene->section[P2E_SEC_FPS_PLAYER].offset);
        walk = fps->move_speed / 60.0f;
    }
    // The rival as client `i` draws it now, against where the server had it at
    // the tick being drawn.
    void watch(unsigned i)
    {
        Peer& p = peers[i];
        const Client& c = *p.client;
        const unsigned other = p.session.player_slot ^ 1u;
        const float* at = c.world.entities[p2e_actor_entity(&c.world, other)].position;
        Smooth& m = smooth[i];
        const std::uint32_t tick = c.game.interpolate.render + (c.game.interpolate.part >= 8u ? 1u : 0u);
        const auto now_ = truth[other].find(tick - 1u), before = truth[other].find(tick - 2u);
        const P2eNetWorldSnapshot& latest = c.game.interpolate.ring[c.game.interpolate.newest];
        const float* newest = latest.actors[other].position;
        const auto far = [](const float* a, const float* b) {
            return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                             (a[2] - b[2]) * (a[2] - b[2]));
        };
        if (m.have && now_ != truth[other].end() && before != truth[other].end()) {
            const float moved = far(now_->second.data(), before->second.data());
            if (moved > walk * 0.5f && moved < walk * 2.0f) {
                const float step = far(at, m.last.data()), away = far(at, now_->second.data());
                m.walking++;
                if (step < walk * 0.1f) m.still++;
                if (far(newest, m.latest.data()) < walk * 0.1f) m.stillLatest++;
                if (step < walk * 8.0f) m.largest = std::max<double>(m.largest, step / walk); // not a respawn
                if (away < 1.0f) {
                    m.away += away;
                    m.awayMost = std::max<double>(m.awayMost, away);
                }
            }
        }
        m.have = true;
        for (unsigned k = 0; k < 3; k++) m.last[k] = at[k], m.latest[k] = newest[k];
    }
    // Hold the state on offer until the clients have it, then compare.
    void settle()
    {
        stepping = false;
        for (int i = 0; i < 120; i++) tick();
        stepping = true;
    }
    void agree()
    {
        const P2eNetArenaServer& g = *server.game;
        for (unsigned n = 0; n < players; n++) {
            Peer& p = peers[n];
            Client& c = *p.client;
            p2e_netarena_client_authority(&c.game, &c.world);
            CHECK(c.game.link.have_snapshot && c.game.link.next_tick == g.tick && !c.game.link.mismatched);
            for (unsigned i = 0; i < P2E_NET_WORLD_VARS; i++) CHECK(c.game.game.var[i] == g.game.var[i]);
            for (unsigned a = 0; a < players; a++) {
                const std::uint32_t entity = p2e_actor_entity(&g.world, a);
                const P2ePlayerState* state = a ? &g.actors.others[a - 1] : &g.world.player;
                const P2ePlayerState* seen = a ? &c.game.actors.others[a - 1] : &c.world.player;
                for (unsigned k = 0; k < 3; k++)
                    CHECK(p2e_netarena_fine(c.world.entities[entity].position[k]) ==
                          p2e_netarena_fine(g.world.entities[entity].position[k]));
                CHECK(p2e_netarena_angle(seen->yaw) == p2e_netarena_angle(state->yaw));
                CHECK(p2e_netarena_angle(seen->pitch) == p2e_netarena_angle(state->pitch));
            }
            for (std::uint32_t i = 0; i < p2e_entity_count(&g.world); i++) {
                if (!((g.replicated[i / 8] >> (i % 8)) & 1)) continue;
                const P2eEntity &mine = c.world.entities[i], &theirs = g.world.entities[i];
                CHECK((mine.flags & P2E_ENTITY_ENABLED) == (theirs.flags & P2E_ENTITY_ENABLED));
                for (unsigned k = 0; k < 3; k++)
                    CHECK(p2e_netarena_coarse(mine.position[k]) == p2e_netarena_coarse(theirs.position[k]));
                for (unsigned k = 0; k < 4; k++)
                    CHECK(p2e_netarena_unit(mine.rotation[k]) == p2e_netarena_unit(theirs.rotation[k]));
            }
            p2e_netarena_client_tick(&c.game, &c.world); // the client's own picture again
            c.world.sound_count = 0;
        }
    }
    bool shown(unsigned i, const char* tag) const
    {
        const P2eWorld& w = peers[i].client->world;
        return p2e_enabled(&w, tagged(w, tag)) != 0;
    }
};

/* With delay, jitter and duplication but nothing lost, what is drawn never
 * stops. */
void unbroken(const Data& data)
{
    auto m = std::make_unique<Match>(data);
    m->loss = 0;
    m->walking(*m->server.game);
    for (int i = 0; i < 900; i++) m->tick();
    for (unsigned i = 0; i < 2; i++) {
        const Match::Smooth& s = m->smooth[i];
        std::printf("no loss %u: still on %lu of %lu walking ticks, at most %.2f walking steps in one\n", i,
                    static_cast<unsigned long>(s.still), static_cast<unsigned long>(s.walking), s.largest);
        CHECK(s.walking > 150 && !s.still && s.largest < 2.0);
    }
}

/* What one client sends and takes, over the ticks of play. */
void rates(const Match& m, std::uint32_t ticks)
{
    for (unsigned i = 0; i < m.players; i++)
        std::printf("%u players, client %u: %.0f bytes/s down, %.0f up (payload, before loss)\n", m.players, i,
                    m.peers[i].down.bytes * 60.0 / ticks, m.peers[i].up.bytes * 60.0 / ticks);
}

void match(const Data& data)
{
    auto m = std::make_unique<Match>(data);
    P2eNetArenaServer& g = *m->server.game;
    m->walking(g);
    for (int guard = 0; guard < 60 * 60 * 6 && !g.game.var[Winner]; guard++) m->tick();
    const std::int32_t* var = g.game.var;
    const int winner = var[Winner];
    std::printf("match: winner side %d after %lu ticks, scores %ld %ld %ld %ld; kills %ld %ld, deaths %ld %ld\n",
                winner - 1, static_cast<unsigned long>(g.tick), static_cast<long>(var[0]), static_cast<long>(var[1]),
                static_cast<long>(var[2]), static_cast<long>(var[3]), static_cast<long>(var[Rifle0] + var[Bolt0]),
                static_cast<long>(var[Rifle1] + var[Bolt1]), static_cast<long>(var[Deaths0]),
                static_cast<long>(var[Deaths1]));
    CHECK(winner > 0 && var[Score0 + winner - 1] == 5);
    rates(*m, m->frame);
    CHECK(var[Rifle0] + var[Bolt0] > 0 && var[Deaths0] > 0 && var[Rifle1] + var[Bolt1] > 0 && var[Deaths1] > 0);
    CHECK(m->lost > 100);
    for (int i = 0; i < 90; i++) m->tick();
    m->settle();
    m->agree();

    // Prediction: each client ran ahead of the server and was right.
    for (unsigned i = 0; i < 2; i++) {
        const Peer& p = m->peers[i];
        const P2ePredict& mine = p.client->game.predict;
        const auto& theirs = m->truth[p.session.player_slot];
        std::vector<float> off;
        for (const auto& [tick, at] : p.predicted) {
            const auto found = theirs.find(tick);
            if (found == theirs.end()) continue;
            const float x = at[0] - found->second[0], y = at[1] - found->second[1], z = at[2] - found->second[2];
            off.push_back(std::sqrt(x * x + y * y + z * z));
        }
        CHECK(off.size() > 600);
        std::sort(off.begin(), off.end());
        const float median = off[off.size() / 2], most = off[off.size() * 99 / 100];
        std::printf("prediction %u: %zu ticks as first predicted against the server, off by %.6f units at the "
                    "median, %.4f at the 99th percentile, %.3f at most\n",
                    i, off.size(), median, most, off.back());
        const P2ePredictStats& s = mine.stats;
        std::printf("corrections %u: %lu of %lu snapshots moved it (%lu blended, %lu snapped), %.4f units on "
                    "average and %.3f at most; %lu commands, %lu replayed, %lu past the history\n",
                    i, static_cast<unsigned long>(s.corrected), static_cast<unsigned long>(s.reconciled),
                    static_cast<unsigned long>(s.blended), static_cast<unsigned long>(s.snapped),
                    s.corrected ? s.error_sum / static_cast<float>(s.corrected) : 0.0f, s.error_max,
                    static_cast<unsigned long>(s.commands), static_cast<unsigned long>(s.replayed),
                    static_cast<unsigned long>(s.overflow));
        CHECK(median < 0.001f && most < 0.25f);
        CHECK(s.commands > 600 && s.reconciled > 150 && s.corrected * 5 < s.reconciled && !s.overflow);
    }

    // Interpolation: the other player moves at every tick, not fifteen times a
    // second, and is where it was a moment ago.
    for (unsigned i = 0; i < 2; i++) {
        const Match::Smooth& s = m->smooth[i];
        const P2eInterpolate& in = m->peers[i].client->game.interpolate;
        CHECK(s.walking > 150);
        std::printf("interpolation %u: of %lu ticks with the rival walking it was drawn still on %.1f%% "
                    "(the newest snapshot alone: %.1f%%), at most %.2f walking steps in one, %.4f units from the "
                    "server's at that tick on average and %.3f at most; %lu ticks held, %lu clock settings\n",
                    i, static_cast<unsigned long>(s.walking), 100.0 * s.still / s.walking,
                    100.0 * s.stillLatest / s.walking, s.largest, s.away / s.walking, s.awayMost,
                    static_cast<unsigned long>(in.held), static_cast<unsigned long>(in.resyncs));
        /* Still only where two snapshots in a row were lost, which the delay
         * of two intervals does not cover. */
        CHECK(s.still * 20 < s.walking && s.stillLatest * 2 > s.walking);
        CHECK(s.largest < 3.0 && s.away / s.walking < 0.05);
    }

    // Each client's views drew its own match and made its own sounds.
    for (unsigned i = 0; i < 2; i++) {
        const int slot = m->peers[i].session.player_slot;
        CHECK(m->shown(i, "arena-result") && m->shown(i, "arena-win") == (winner == slot + 1));
        CHECK(m->shown(i, "arena-lose") == (winner > 2));
        CHECK(m->shown(i, "arena-rival") == (winner <= 2 && winner != slot + 1));
        CHECK(m->shown(i, "arena-score-1") == (slot == 0) && m->shown(i, "arena-score-2") == (slot == 1));
        CHECK(!m->shown(i, "arena-score") && m->shown(i, "arena-hp-2") == (slot == 1));
        CHECK(m->peers[i].sounds > 0);
        const P2eWorld& w = m->peers[i].client->world;
        const std::uint32_t own = p2e_actor_entity(&w, static_cast<std::uint32_t>(slot));
        CHECK(w.view_slot == slot);
        CHECK(w.view_camera == own || w.view_camera == tagged(w, "arena-spectator"));
        // Its own body is not drawn around its camera; the other's is.
        const std::uint32_t first = tagged(w, "arena-body");
        const std::uint32_t second = p2e_find(&w, p2e_hash("arena-body"), first);
        CHECK(w.entities[slot ? second : first].scale[0] == 0.0f);
        CHECK(w.entities[slot ? first : second].scale[0] > 0.0f);
    }

    std::printf("snapshots: %llu sent, %.0f bytes on average, %zu at most; %lu entities at most, %lu omitted\n",
                static_cast<unsigned long long>(m->snapshotCount),
                static_cast<double>(m->snapshotBytes) / static_cast<double>(m->snapshotCount), m->largest,
                static_cast<unsigned long>(g.most_entities), static_cast<unsigned long>(g.omitted_entities));
    std::printf("server: %.1f us a tick on average, %.0f at worst, over %lu ticks; %lu datagrams lost\n",
                m->stepTotal / m->steps, m->stepWorst, static_cast<unsigned long>(m->steps),
                static_cast<unsigned long>(m->lost));
    CHECK(!g.omitted_entities && m->largest <= P2E_NET_MAX_BYTES);

    // Start restarts the match, and both clients follow.
    m->restart = true;
    for (int guard = 0; guard < 600 && g.game.var[Winner]; guard++) m->tick();
    m->restart = false;
    CHECK(!g.game.var[Winner] && g.scene_changes == 1);
    for (int i = 0; i < 120; i++) m->tick();
    m->settle();
    m->agree();
    for (unsigned i = 0; i < 2; i++) CHECK(!m->shown(i, "arena-result") && !m->shown(i, "arena-win"));
}

/* Whether the sight line passes through the middle of a second player's box
 * drawn at `at`: 0.2 of its 0.32 units of half width. The client keeps no
 * health, so the runtime's own shot test cannot be asked. */
bool over(const float eye[3], const float dir[3], const float at[3])
{
    const float along = (at[0] - eye[0]) / dir[0];
    return along > 0 && std::fabs(eye[1] + dir[1] * along - at[1]) < 0.4f &&
           std::fabs(eye[2] + dir[2] * along - at[2]) < 0.2f;
}

void crowd(const Data& data, unsigned players)
{
    auto m = std::make_unique<Match>(data, players);
    P2eNetArenaServer& g = *m->server.game;
    for (int guard = 0; guard < 60 * 60 * 8 && !g.game.var[Winner]; guard++) m->tick();
    const std::int32_t* var = g.game.var;
    const int winner = var[Winner];
    const std::uint32_t frames = m->frame;
    std::printf("%u players: winner side %d after %lu ticks, scores %ld %ld %ld %ld; %lu shots judged, %lu "
                "rewound, at most %lu ticks\n",
                players, winner - 1, static_cast<unsigned long>(g.tick), static_cast<long>(var[0]),
                static_cast<long>(var[1]), static_cast<long>(var[2]), static_cast<long>(var[3]),
                static_cast<unsigned long>(g.lag.stats.shots), static_cast<unsigned long>(g.lag.stats.rewound),
                static_cast<unsigned long>(g.lag.stats.most_ticks));
    CHECK(winner > 0 && var[Score0 + winner - 1] == 5);
    CHECK(var[TwoPlayers] == static_cast<int>(players) - 1);
    CHECK(g.lag.stats.rewound > 0 && !g.lag.stats.omitted);
    for (int i = 0; i < 90; i++) m->tick();
    rates(*m, frames);
    m->settle();
    m->agree();
    // A drone for each side without a person, and none for the others.
    std::uint32_t bot = P2E_NONE;
    for (unsigned side = 1; side < 4; side++) {
        bot = tagged(g.world, "arena-bot", bot);
        if (side < players) CHECK(!p2e_enabled(&g.world, bot));
    }
    for (unsigned i = 0; i < players; i++) {
        const Peer& p = m->peers[i];
        const int slot = p.session.player_slot;
        const P2ePredictStats& s = p.client->game.predict.stats;
        std::printf("corrections %u of %u: %lu of %lu snapshots, at most %.3f units, %lu snapped\n", i, players,
                    static_cast<unsigned long>(s.corrected), static_cast<unsigned long>(s.reconciled), s.error_max,
                    static_cast<unsigned long>(s.snapped));
        CHECK(s.commands > 300 && s.reconciled > 75 && s.corrected * 5 < s.reconciled && !s.overflow);
        const P2eWorld& w = p.client->world;
        CHECK(w.view_slot == slot && m->shown(i, "arena-result") && m->shown(i, "arena-win") == (winner == slot + 1));
        CHECK(m->shown(i, "arena-lose") == (winner > static_cast<int>(players)));
        const char* scores[4] = {"arena-score-1", "arena-score-2", "arena-score-3", "arena-score-4"};
        const char* healths[4] = {"arena-hp", "arena-hp-2", "arena-hp-3", "arena-hp-4"};
        // Among three or more the first two have their own line: the sides named "B" and "C" are people.
        const char* crowded[2] = {"arena-score-1-all", "arena-score-2-all"};
        for (int k = 0; k < 4; k++) {
            CHECK(m->shown(i, scores[k]) == (slot == k && (k >= 2 || players == 2)));
            if (k < 2) CHECK(m->shown(i, crowded[k]) == (slot == k && players > 2));
            CHECK(m->shown(i, healths[k]) == (slot == k));
        }
        // Its own body is not drawn around its camera; the others' are.
        std::uint32_t body = P2E_NONE;
        for (int k = 0; k < static_cast<int>(players); k++) {
            body = tagged(w, "arena-body", body);
            CHECK((w.entities[body].scale[0] == 0.0f) == (slot == k));
        }
    }
    std::printf("%u players: snapshots %zu bytes at most, %lu entities at most, %lu omitted; %.1f us a tick\n",
                players, m->largest, static_cast<unsigned long>(g.most_entities),
                static_cast<unsigned long>(g.omitted_entities), m->stepTotal / m->steps);
    CHECK(!g.omitted_entities && m->largest <= P2E_NET_MAX_BYTES);
}

/* The rival walks to and fro across the other's line of fire, who shoots only
 * when the crosshair is on it in what the client draws. */
void shooting(const Data& data, bool compensate)
{
    auto m = std::make_unique<Match>(data);
    P2eNetArenaServer& g = *m->server.game;
    g.lag.off = !compensate;
    std::uint32_t fired = 0, cooled = 0;
    bool aiming = false;
    m->each = [&] {
        for (std::uint32_t bot = P2E_NONE; (bot = tagged(g.world, "arena-bot", bot)) != P2E_NONE;)
            p2e_despawn(&g.world, bot);
        p2e_set_health(&g.world, p2e_player(&g.world), 100);
        p2e_set_health(&g.world, g.guest, 100);
    };
    m->drive = [&](unsigned, Client& c, unsigned slot) {
        P2eNetInputSample held{};
        if (slot == 1) { // the walker
            if (aiming) held.left_x = (m->frame / 30u) % 2u ? 32767 : -32767;
            return held;
        }
        float eye[3], dir[3];
        if (aiming && m->frame > cooled && p2e_actor_aim(&c.world, 0, eye, dir) &&
            over(eye, dir, c.world.entities[p2e_actor_entity(&c.world, 1)].position)) {
            held.buttons = P2E_PAD_R1;
            cooled = m->frame + 20u; // past the rifle's own 13 ticks
            ++fired;
        }
        return held;
    };
    for (int i = 0; i < 120; i++) m->tick();
    const float left[3] = {-2.0f, 1.5f, 6.0f}, right[3] = {2.0f, 1.5f, 6.0f};
    CHECK(p2e_actor_place(&g.world, 0, left, -1.5707963f) && p2e_actor_place(&g.world, 1, right, 1.5707963f));
    for (int i = 0; i < 90; i++) m->tick();
    aiming = true;
    for (int i = 0; i < 2400; i++) m->tick();
    aiming = false;
    for (int i = 0; i < 90; i++) m->tick();
    const std::uint32_t hits = static_cast<std::uint32_t>(g.game.var[Hurts1]);
    const std::uint32_t shots = static_cast<std::uint32_t>(g.game.var[Arc0]);
    std::printf("shots on target in the shooter's view, compensation %s: %lu of %lu hit (%lu commands); "
                "rewound %lu, at most %lu ticks, %lu cut to the limit\n",
                compensate ? "on" : "off", static_cast<unsigned long>(hits), static_cast<unsigned long>(shots),
                static_cast<unsigned long>(fired), static_cast<unsigned long>(g.lag.stats.rewound),
                static_cast<unsigned long>(g.lag.stats.most_ticks), static_cast<unsigned long>(g.lag.stats.limited));
    CHECK(shots > 30 && shots <= fired);
    if (compensate) CHECK(hits * 10 >= shots * 9);
    else CHECK(hits * 2 < shots);
}

} // namespace

int main()
{
    Data data;
    load(data);
    actors(data);
    snapshots(data);
    compensation(data);
    unbroken(data);
    match(data);
    shooting(data, true);
    shooting(data, false);
    crowd(data, 3);
    crowd(data, 4);
    return checkResult();
}
