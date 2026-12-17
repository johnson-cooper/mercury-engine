// The arena's match lifecycle (p2e/netmatch.h with p2e/netarena.h): a server
// and scripted clients over an impaired in-process link play several matches
// across a rotation of two maps, with players who leave and rejoin in each
// state. No sockets; the clock is the frame count (60 a second).
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

#include "../support/check.hpp"
#include "arena_tool.h"
#include "cook.hpp"
#include "p2e/loopback.h"
#include "p2e/netarena.h"
#include "project.hpp"

namespace fs = std::filesystem;

namespace {
struct alignas(16) Block { std::uint8_t bytes[16]; };

struct Data {
    std::vector<Block> bytes;
    P2ePak pak{};
    std::uint32_t scenes[2] = {0, 0};
};

void load(Data& data)
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-netlobby-" + p2e::idToString(p2e::newId()));
    fs::create_directories(dir);
    const p2e::Project project = p2e::createArenaProject(dir, "Foundry Circuit");
    const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project));
    CHECK(cooked.blockers.empty() && cooked.warnings.empty());
    fs::remove_all(dir);
    data.bytes.assign((cooked.pak.size() + 15) / 16, Block{});
    std::memcpy(data.bytes.data(), cooked.pak.data(), cooked.pak.size());
    CHECK(p2e_pak_open(&data.pak, data.bytes.data(), cooked.pak.size()) == P2E_OK);
    // The template has two arena maps: the startup scene first, then the other.
    unsigned found = 1;
    data.scenes[0] = data.pak.header->startup_scene;
    for (std::uint32_t i = 0; i < data.pak.header->asset_count; i++)
        if (data.pak.entries[i].type == P2E_ASSET_SCENE && i != data.scenes[0] && found < 2) data.scenes[found++] = i;
    CHECK(found == 2);
}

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
    struct Flying { std::uint32_t due; std::vector<std::uint8_t> bytes; };
    std::vector<Flying> air;
};

constexpr unsigned kLoss = 10, kDuplicate = 5, kDelay = 3, kJitter = 3; // percent, percent, ticks, ticks
constexpr unsigned kIdleMs = 3000;

// A player's program: a client with its own address, which can be taken away.
struct Peer {
    std::vector<Block> arena;
    P2eWorld world{};
    P2eNetArenaClient game{};
    P2eNetClient session{};
    Path up, down;
    ArenaHunt hunt{};
    P2eUdpEndpoint address{};
    bool active = false;
    unsigned ready = 0; // ticks the ready button has still to be held
    std::vector<unsigned> states; // the lifecycle states it has been told, in order of change
    std::vector<std::uint64_t> scenes; // the scenes it has followed
};

struct Lobby {
    const Data& data;
    Random random{0x6c6f626279ull};
    std::uint32_t frame = 0;
    unsigned loss = kLoss;
    std::vector<Block> arena;
    P2eNetArenaServer server{};
    P2eNetServer session{};
    std::vector<std::unique_ptr<Peer>> peers;
    std::uint16_t next_port = 7001;
    bool classic = false;

    Lobby(const Data& d, const P2eNetMatchConfig& match, unsigned players, std::uint32_t score_limit,
          std::vector<std::uint32_t> rotation)
        : data(d)
    {
        arena.assign((p2e_pak_world_memory(&d.pak) + 15) / 16, Block{});
        P2eNetArenaConfig config{};
        config.pak = &d.pak;
        config.arena = arena.data();
        config.arena_size = arena.size() * sizeof(Block);
        config.guest_id = p2e::kArenaGuestId;
        config.more_ids[0] = p2e::kArenaThirdId;
        config.more_ids[1] = p2e::kArenaFourthId;
        config.behaviours = p2e_behaviours;
        config.behaviour_count = p2e_behaviour_count;
        config.players = players;
        config.match = &match;
        config.rotation = rotation.data();
        config.score_limit = score_limit;
        CHECK(p2e_netarena_server_init(&server, &config) == P2E_OK);
        CHECK(p2e_net_server_init(&session, players, p2e_netarena_fingerprint(&d.pak), 60, 15));
        session.idle_ms = kIdleMs;
    }
    std::uint64_t now() const { return frame * 1000ull / 60; }
    const P2eNetMatch& match() const { return server.match; }
    unsigned state() const { return server.match.state; }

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
            if (random.next() % 100 < loss) continue;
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

    // A new program takes a seat: its own address, so the server cannot tell it from a stranger.
    Peer* join()
    {
        auto p = std::make_unique<Peer>();
        p->arena.assign(arena.size(), Block{});
        CHECK(p2e_netarena_client_init(&p->game, &p->world, &data.pak, p->arena.data(), p->arena.size() * sizeof(Block),
                                       p2e::kArenaGuestId, p2e_behaviours, p2e_behaviour_count) == P2E_OK);
        CHECK(p2e_netarena_client_add(&p->game, &p->world, p2e::kArenaThirdId) == P2E_OK);
        CHECK(p2e_netarena_client_add(&p->game, &p->world, p2e::kArenaFourthId) == P2E_OK);
        p->address = {{127, 0, 0, 1}, next_port++};
        CHECK(p2e_net_client_start(&p->session, &kServer, p->address.port * 7919ull, p2e_netarena_fingerprint(&data.pak),
                                   now()));
        p->active = true;
        peers.push_back(std::move(p));
        return peers.back().get();
    }
    // It goes away without a word, as a console with its cable pulled.
    static void leave(Peer* p) { p->active = false; }

    static inline const P2eUdpEndpoint kServer = {{127, 0, 0, 1}, 7000};
    Peer* peer_of(const P2eUdpEndpoint& at)
    {
        for (auto& p : peers)
            if (p->address.port == at.port) return p.get();
        return nullptr;
    }
    void sync()
    {
        for (unsigned i = 0; i < server.players; i++)
            p2e_netarena_server_slot(&server, i, session.slots[i].established ? session.slots[i].session : 0);
    }
    void publish()
    {
        static P2eNetWorldSnapshot shot;
        CHECK(p2e_netarena_server_snapshot(&server, &shot));
        for (unsigned slot = 0; slot < server.players; slot++) {
            if (!session.slots[slot].established) continue;
            Peer* p = peer_of(session.slots[slot].peer);
            if (!p) continue;
            const std::uint32_t sequence = session.slots[slot].next_sequence;
            if (p2e_net_server_send_world(&session, now(), slot, &shot, send, &p->down) == P2E_NET_SENT)
                p2e_netarena_server_sent(&server, slot, sequence, shot.next_tick);
            launch(p->down);
        }
    }
    // What a player holds: ready when asked, the hunt while playing, nothing else.
    P2eNetInputSample held(Peer& p)
    {
        P2eNetInputSample h{};
        const P2eNetMatchView& m = p.game.match;
        if (m.seen && m.info.state != P2E_NETMATCH_PLAYING) {
            if (m.info.state == P2E_NETMATCH_READY && !((m.info.ready >> p.session.player_slot) & 1u) && !p.ready)
                p.ready = 12;
            if (p.ready) {
                --p.ready;
                h.buttons = P2E_PAD_START;
            }
            return h;
        }
        p.ready = 0;
        return arena_hunt(&p.world, p.session.player_slot, &p.hunt);
    }
    void tick()
    {
        frame++;
        for (auto& p : peers) {
            if (!p->active) {
                p->up.air.clear();
                p->down.air.clear();
                continue;
            }
            land(p->up, [&](const std::vector<std::uint8_t>& d) {
                P2eNetInput in{};
                unsigned slot = 0;
                if (p2e_net_server_receive_input(&session, now(), server.tick, &p->address, d.data(), d.size(), send,
                                                 &p->down, &slot, &in) == P2E_NET_DELIVERED) {
                    sync();
                    p2e_netarena_server_input(&server, slot, &in, &session.slots[slot].input_ack);
                }
                launch(p->down);
            });
        }
        p2e_net_server_expire(&session, now());
        sync();
        CHECK(p2e_netarena_server_step(&server) == P2E_OK);
        if (p2e_netarena_server_snapshot_due(&server)) publish();
        for (auto& pp : peers) {
            Peer& p = *pp;
            if (!p.active) continue;
            P2ePak const* pak = &data.pak;
            P2eNetPlayGame g = p2e_netarena_playing(&p.game, &p.world);
            if (p.session.phase == P2E_NET_ESTABLISHED) p2e_netarena_client_slot(&p.game, &p.world, p.session.player_slot);
            land(p.down, [&](const std::vector<std::uint8_t>& d) {
                g.receive(g.self, &p.world, &p.session, now(), &kServer, d.data(), d.size());
            });
            p2e_net_client_poll(&p.session, now(), send, &p.up);
            if (p.game.want_scene != P2E_NONE) {
                CHECK(p2e_world_init(&p.world, pak, p.game.want_scene, p.arena.data(), p.arena.size() * sizeof(Block)) ==
                      P2E_OK);
                CHECK(p2e_netarena_client_entered(&p.game, &p.world) == P2E_OK);
                p.scenes.push_back(pak->entries[p.world.scene_entry].asset_id);
            }
            if (p.game.match.seen && (p.states.empty() || p.states.back() != p.game.match.info.state))
                p.states.push_back(p.game.match.info.state);
            if (p.session.phase == P2E_NET_ESTABLISHED && p.game.link.have_snapshot) {
                const P2eNetInputSample h = held(p);
                p2e_netarena_client_send(&p.game, &p.world, &p.session, now(), &h, send, &p.up);
                p2e_netarena_client_tick(&p.game, &p.world);
                p.world.sound_count = 0;
            }
            launch(p.up);
        }
    }
    // Runs until `done` or the limit; whether it was reached.
    bool until(const std::function<bool()>& done, unsigned seconds)
    {
        for (unsigned n = 0; n < seconds * 60u; n++) {
            if (done()) return true;
            tick();
        }
        return done();
    }
    void run(unsigned seconds) { until([] { return false; }, seconds); }
    unsigned seated() const
    {
        unsigned n = 0;
        for (unsigned i = 0; i < server.players; i++) n += session.slots[i].established != 0;
        return n;
    }
    unsigned seated_state(const Peer& p) const
    {
        return p.game.match.seen ? p.game.match.info.state : 99u;
    }
};

P2eNetMatchConfig config(unsigned seats, unsigned min, bool ready, unsigned maps, unsigned countdown_s)
{
    P2eNetMatchConfig c{};
    c.seats = static_cast<std::uint8_t>(seats);
    c.min_players = static_cast<std::uint8_t>(min);
    c.ready_required = ready;
    c.maps = static_cast<std::uint8_t>(maps);
    c.countdown_ticks = countdown_s * 60;
    c.results_ticks = 3 * 60;
    return c;
}

bool contains(const std::vector<unsigned>& seen, unsigned a, unsigned b)
{
    // `a` was followed by `b` at some point, with nothing between.
    for (std::size_t i = 0; i + 1 < seen.size(); i++)
        if (seen[i] == a && seen[i + 1] == b) return true;
    return false;
}

// Waiting, the ready check and the countdown, with players who leave, join and rejoin.
void lobby(const Data& data)
{
    Lobby l(data, config(3, 2, true, 2, 6), 3, 2, {data.scenes[0], data.scenes[1]});
    P2eNetArenaServer& g = l.server;
    CHECK(l.state() == P2E_NETMATCH_WAITING && g.lifecycle && g.world.scene_entry == data.scenes[0]);

    // Nobody: the world and the match wait, and the tick counts.
    l.run(2);
    CHECK(l.state() == P2E_NETMATCH_WAITING && g.tick == 120 && !g.match.number);
    // The mode variable tells the script it is hosted; play has not begun.
    CHECK(g.game.var[P2E_NETARENA_MODE_VAR] == (std::int32_t)(P2E_NETARENA_HOSTED | 2u));

    // One player of the two needed.
    Peer* a = l.join();
    CHECK(l.until([&] { return l.seated() == 1 && a->game.match.seen; }, 5));
    l.run(2);
    CHECK(l.state() == P2E_NETMATCH_WAITING && a->game.match.info.state == P2E_NETMATCH_WAITING &&
          a->game.match.info.seated == 1 && a->game.match.seats == 3);
    // A second completes the minimum: the ready check, and nothing moves until both say so.
    Peer* b = l.join();
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_READY; }, 5));
    // a and b press by themselves; hold a back by taking the program's button away: it is told, it presses.
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_COUNTDOWN; }, 8));
    CHECK(a->game.match.seen && contains(a->states, P2E_NETMATCH_WAITING, P2E_NETMATCH_READY));

    // A third who comes in during the countdown has not said ready: the countdown stops, the check returns.
    const std::uint32_t cancelled = g.match.cancelled;
    Peer* c = l.join();
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_READY && g.match.cancelled == cancelled + 1; }, 8));
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_COUNTDOWN; }, 8)); // all three ready
    CHECK(g.match.seated == 7);

    // One of them leaves during the countdown: it stops, and the seat is free once the player has been silent
    // for the rejoin time. The others go back to the check and ready again.
    Lobby::leave(b);
    CHECK(l.until([&] { return l.state() != P2E_NETMATCH_COUNTDOWN; }, 10));
    CHECK(g.match.cancelled == cancelled + 2 && l.state() != P2E_NETMATCH_PLAYING);
    CHECK(l.until([&] { return l.seated() == 2; }, 5));
    // The same player comes back with another program: it takes the free seat, and everyone is asked again.
    Peer* b2 = l.join();
    CHECK(l.until([&] { return l.seated() == 3; }, 6));
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_PLAYING; }, 20));
    CHECK(g.match.number == 1 && l.seated() == 3);
    CHECK(a->game.match.info.state == P2E_NETMATCH_PLAYING || a->game.match.info.state == P2E_NETMATCH_COUNTDOWN);
    (void)c;
    (void)b2;
}

// Leaving and joining during play, the end of a match, the rotation and what is reset.
void matches(const Data& data)
{
    Lobby l(data, config(3, 2, false, 2, 2), 3, 40, {data.scenes[0], data.scenes[1]});
    P2eNetArenaServer& g = l.server;
    Peer* a = l.join();
    Peer* b = l.join();
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_PLAYING; }, 10)); // no ready check, two of three seated
    CHECK(g.match.number == 1 && g.game.var[P2E_NETARENA_MODE_VAR] ==
                                      (std::int32_t)(P2E_NETARENA_HOSTED | P2E_NETARENA_PLAYING | 40u));
    const std::uint32_t loads = g.loads;
    // The third seat has nobody: it has no body in this match.
    const std::uint32_t third = p2e_actor_entity(&g.world, 2);
    l.run(2);
    CHECK(!p2e_enabled(&g.world, third) && !p2e_health(&g.world, third));

    // A player leaves in play: the match goes on, the seat is held for the rejoin time and then freed.
    const unsigned freed = b->session.player_slot;
    Lobby::leave(b);
    l.run(1);
    CHECK(l.state() == P2E_NETMATCH_PLAYING && l.seated() == 2);
    CHECK(l.until([&] { return l.seated() == 1; }, 6));
    const std::uint32_t second = p2e_actor_entity(&g.world, freed);
    l.run(1);
    CHECK(l.state() == P2E_NETMATCH_PLAYING && !p2e_enabled(&g.world, second)); // the body is gone with the seat

    // A late joiner takes a free seat, mid-match: a fresh body at the rules' next respawn, with the same
    // match, the same map, and nobody else's scores touched.
    std::int32_t scores[4];
    for (int i = 0; i < 4; i++) scores[i] = g.game.var[i];
    const std::uint32_t number = g.match.number;
    Peer* late = l.join();
    CHECK(l.until([&] { return l.seated() == 2; }, 6));
    l.run(1);
    CHECK(l.state() == P2E_NETMATCH_PLAYING && g.match.number == number && g.loads == loads);
    for (int i = 0; i < 4; i++) CHECK(g.game.var[i] >= scores[i]); // scores only rise within a match
    CHECK(l.until([&] {
        for (unsigned s = 0; s < 3; s++)
            if (l.session.slots[s].established && l.session.slots[s].peer.port == late->address.port)
                return p2e_enabled(&g.world, p2e_actor_entity(&g.world, s)) &&
                       p2e_health(&g.world, p2e_actor_entity(&g.world, s)) > 0;
        return false;
    }, 8));
    CHECK(l.state() == P2E_NETMATCH_PLAYING);

    // Played out to a score limit of two, which the server lowers here: results, then the second map, with the
    // scores back at zero.
    g.score_limit = 2;
    p2e_set_var(&g.world, P2E_NETARENA_MODE_VAR, (std::int32_t)(P2E_NETARENA_HOSTED | P2E_NETARENA_PLAYING | 2u));
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_RESULTS; }, 120));
    CHECK(g.results == 1 && g.result.winner != 0 && g.result.number == 1 && g.result.map == 0);
    const int top = std::max({g.result.scores[0], g.result.scores[1], g.result.scores[2], g.result.scores[3]});
    CHECK(top == 2); // the limit set by the server, not the script's five
    CHECK(a->game.match.seen);
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_COUNTDOWN && g.world.scene_entry == data.scenes[1]; }, 10));
    CHECK(g.match.map == 1 && g.loads == loads + 1);
    for (int i = 0; i < 4; i++) CHECK(g.game.var[i] == 0 && g.game.var[P2E_NETARENA_WINNER_VAR] == 0);
    // Both clients followed to the new scene, and after it show its state.
    CHECK(l.until([&] { return a->game.match.info.state == P2E_NETMATCH_COUNTDOWN &&
                                a->world.scene_entry == data.scenes[1]; }, 10));
    CHECK(a->scenes.size() == 1 && a->scenes[0] == data.pak.entries[data.scenes[1]].asset_id);
    CHECK(a->game.game.var[0] == 0 && a->game.game.var[P2E_NETARENA_WINNER_VAR] == 0);

    // The second map, then the first again; and everyone leaving in the middle of play ends nothing but sends the
    // server back to the lobby on the same map.
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_PLAYING; }, 10));
    CHECK(l.until([&] { return g.results == 2 && l.state() == P2E_NETMATCH_RESULTS; }, 120));
    CHECK(g.result.map == 1 && g.result.number == 2 && g.result.scene_entry == data.scenes[1]);
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_COUNTDOWN; }, 10));
    CHECK(g.match.map == 0 && g.world.scene_entry == data.scenes[0]);
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_PLAYING; }, 10));
    const std::uint32_t before = g.loads;
    Lobby::leave(a);
    Lobby::leave(late);
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_WAITING; }, 10));
    CHECK(g.match.abandoned == 1 && g.loads == before + 1 && g.match.map == 0 && g.results == 2);
    // And the lobby takes players again: a third match, on the first map.
    Peer* d = l.join();
    Peer* e = l.join();
    CHECK(l.until([&] { return g.match.number == 4 && l.state() == P2E_NETMATCH_PLAYING; }, 20));
    CHECK(l.until([&] { return g.results == 3; }, 120));
    CHECK(g.result.number == 4 && g.result.map == 0);
    CHECK(d->game.match.seen && e->game.match.seen);
}

// A time limit ends the match for the server alone, with a leader or a draw.
void limit(const Data& data)
{
    P2eNetMatchConfig c = config(2, 1, false, 1, 1);
    c.limit_ticks = 20 * 60;
    Lobby l(data, c, 2, 0, {data.scenes[0]});
    P2eNetArenaServer& g = l.server;
    Peer* a = l.join();
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_PLAYING; }, 10));
    // With a limit the clients are told the seconds left.
    CHECK(l.until([&] { return a->game.match.info.state == P2E_NETMATCH_PLAYING && a->game.match.info.seconds > 0; }, 5));
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_RESULTS; }, 40));
    CHECK(g.results == 1 && g.result.timed_out && g.result.ticks >= 20 * 60 - 2 && g.result.ticks <= 20 * 60 + 2);
    CHECK(g.result.winner != 0); // the leader, or a draw
    CHECK(g.match.timed_out == 1);
    // The result stays in the variable every client reads.
    CHECK(l.until([&] { return a->game.game.var[P2E_NETARENA_WINNER_VAR] == g.result.winner; }, 5));
    // One map repeats: the next match is on the same scene, from zero.
    CHECK(l.until([&] { return l.state() == P2E_NETMATCH_COUNTDOWN; }, 10));
    CHECK(g.world.scene_entry == data.scenes[0] && g.game.var[0] == 0 && !g.game.var[P2E_NETARENA_WINNER_VAR]);
}

// The classic server, with no lifecycle, reports play from the first tick.
void classic(const Data& data)
{
    std::vector<Block> arena((p2e_pak_world_memory(&data.pak) + 15) / 16);
    P2eNetArenaConfig config{};
    config.pak = &data.pak;
    config.arena = arena.data();
    config.arena_size = arena.size() * sizeof(Block);
    config.guest_id = p2e::kArenaGuestId;
    config.more_ids[0] = p2e::kArenaThirdId;
    config.more_ids[1] = p2e::kArenaFourthId;
    config.behaviours = p2e_behaviours;
    config.behaviour_count = p2e_behaviour_count;
    config.players = 2;
    P2eNetArenaServer g{};
    CHECK(p2e_netarena_server_init(&g, &config) == P2E_OK && !g.lifecycle);
    p2e_netarena_server_slot(&g, 1, 77);
    CHECK(p2e_netarena_server_step(&g) == P2E_OK);
    CHECK(p2e_netarena_server_step(&g) == P2E_OK);
    static P2eNetWorldSnapshot shot;
    CHECK(p2e_netarena_server_snapshot(&g, &shot));
    CHECK(shot.match.state == P2E_NETMATCH_PLAYING && shot.match.seated == 2 && shot.match.seats == 2 && !shot.match.seconds);
    // A lifecycle with the wrong seats or rotation is refused.
    P2eNetMatchConfig m = ::config(3, 2, false, 1, 1);
    const std::uint32_t rotation[1] = {data.scenes[0]};
    config.match = &m;
    config.rotation = rotation;
    CHECK(p2e_netarena_server_init(&g, &config) == P2E_ERR_LIMIT); // seats 3, players 2
    m = ::config(2, 1, false, 2, 1);
    const std::uint32_t half_bad[2] = {data.scenes[0], 0xfffffff0u};
    config.rotation = half_bad;
    CHECK(p2e_netarena_server_init(&g, &config) == P2E_ERR_FORMAT); // the second entry of two is not a scene
    config.rotation = nullptr;
    CHECK(p2e_netarena_server_init(&g, &config) == P2E_ERR_LIMIT);
    m = ::config(2, 1, false, 1, 1);
    const std::uint32_t not_a_scene[1] = {0xfffffff0u};
    config.rotation = not_a_scene;
    CHECK(p2e_netarena_server_init(&g, &config) == P2E_ERR_FORMAT);
    config.rotation = rotation;
    config.score_limit = 100;
    CHECK(p2e_netarena_server_init(&g, &config) == P2E_ERR_LIMIT);
}
} // namespace

int main()
{
    Data data;
    load(data);
    classic(data);
    lobby(data);
    matches(data);
    limit(data);
    return checkResult();
}
