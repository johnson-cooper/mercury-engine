// The arena over the network (contract C14): two first-person actors in the
// shared runtime, the world snapshot's meaning, and a whole match between a
// server and two scripted clients over a lossy, delaying in-process transport.
// No sockets and no clocks but the one that times the server.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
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

void load(Data& data)
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-netarena-" + p2e::idToString(p2e::newId()));
    fs::create_directories(dir);
    const p2e::Project project = p2e::createArenaProject(dir, "Foundry Circuit");
    const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project));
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
    CHECK(p2e_actors_bind(&a.actors, &w, p2e::kArenaGuestId) == P2E_OK);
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
                                          p2e::kArenaGuestId, p2e_behaviours, p2e_behaviour_count, players};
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
    }
};

void snapshots(const Data& data)
{
    std::vector<Block> arena = data.arena();
    P2eNetArenaConfig config = {&data.pak, arena.data(), arena.size() * sizeof(Block), p2e::kArenaGuestId,
                                p2e_behaviours, p2e_behaviour_count, 3};
    auto unused = std::make_unique<P2eNetArenaServer>();
    CHECK(p2e_netarena_server_init(unused.get(), &config) == P2E_ERR_LIMIT);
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
    Server server;
    P2eNetServer session{};
    Peer peers[2];
    bool started = false, stepping = true, restart = false;
    std::uint64_t snapshotBytes = 0, snapshotCount = 0;
    std::size_t largest = 0;
    double stepTotal = 0, stepWorst = 0;
    std::uint32_t steps = 0;
    // Where the server had each player after the command of a tick, while it moved.
    std::map<std::uint32_t, std::array<float, 3>> truth[2];
    // How the other player was drawn: each tick on which it was walking.
    struct Smooth {
        std::array<float, 3> last{};
        bool have = false;
        std::uint32_t walking = 0, still = 0, stillLatest = 0;
        double largest = 0, away = 0, awayMost = 0;
        std::array<float, 3> latest{};
    } smooth[2];
    float walk = 0; // units a tick

    explicit Match(const Data& d) : data(d), server(d)
    {
        CHECK(p2e_net_server_init(&session, 2, p2e_netarena_fingerprint(&d.pak), 60, 15));
        for (unsigned i = 0; i < 2; i++) {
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
        for (unsigned i = 0; i < 2; i++)
            p2e_netarena_server_slot(server.game.get(), i,
                                     session.slots[i].established ? session.slots[i].session : 0);
    }
    void publish()
    {
        static P2eNetWorldSnapshot shot;
        CHECK(p2e_netarena_server_snapshot(server.game.get(), &shot));
        for (unsigned slot = 0; slot < 2; slot++) {
            if (!session.slots[slot].established) continue;
            Peer& p = peers[session.slots[slot].peer.port - 7001u];
            p2e_net_server_send_world(&session, now(), slot, &shot, send, &p.down);
            launch(p.down);
        }
    }
    void tick()
    {
        P2eNetArenaServer& g = *server.game;
        frame++;
        for (unsigned i = 0; i < 2; i++) {
            const P2eUdpEndpoint from = {{127, 0, 0, 1}, static_cast<std::uint16_t>(7001 + i)};
            land(peers[i].up, [&](const std::vector<std::uint8_t>& d) {
                P2eNetInput in{};
                unsigned slot = 0;
                if (p2e_net_server_receive_input(&session, now(), g.tick, &from, d.data(), d.size(), send,
                                                 &peers[i].down, &slot, &in) == P2E_NET_DELIVERED) {
                    syncSlots();
                    p2e_netarena_server_input(&g, slot, &in);
                }
                launch(peers[i].down);
            });
        }
        p2e_net_server_expire(&session, now());
        syncSlots();
        for (unsigned i = 0; i < 2; i++) {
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
                    P2eNetInputSample held = arena_hunt(&c.world, p.session.player_slot, &p.hunt);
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
                if (stepping) watch(i);
            }
            launch(p.up);
        }
        if (!started) started = session.slots[0].established && session.slots[1].established;
        if (started && stepping) {
            const auto from = std::chrono::steady_clock::now();
            const std::uint32_t applied = g.tick;
            CHECK(p2e_netarena_server_step(&g) == P2E_OK);
            for (unsigned a = 0; a < 2; a++) {
                const std::uint32_t entity = a ? g.guest : p2e_player(&g.world);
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
        for (auto& p : peers) {
            Client& c = *p.client;
            p2e_netarena_client_authority(&c.game, &c.world);
            CHECK(c.game.link.have_snapshot && c.game.link.next_tick == g.tick && !c.game.link.mismatched);
            for (unsigned i = 0; i < P2E_NET_WORLD_VARS; i++) CHECK(c.game.game.var[i] == g.game.var[i]);
            const std::uint32_t entity[2] = {p2e_player(&g.world), g.guest};
            const P2ePlayerState* state[2] = {&g.world.player, &g.actors.others[0]};
            const P2ePlayerState* seen[2] = {&c.world.player, &c.game.actors.others[0]};
            for (unsigned a = 0; a < 2; a++) {
                for (unsigned k = 0; k < 3; k++)
                    CHECK(p2e_netarena_fine(c.world.entities[entity[a]].position[k]) ==
                          p2e_netarena_fine(g.world.entities[entity[a]].position[k]));
                CHECK(p2e_netarena_angle(seen[a]->yaw) == p2e_netarena_angle(state[a]->yaw));
                CHECK(p2e_netarena_angle(seen[a]->pitch) == p2e_netarena_angle(state[a]->pitch));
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

} // namespace

int main()
{
    Data data;
    load(data);
    actors(data);
    snapshots(data);
    unbroken(data);
    match(data);
    return checkResult();
}
