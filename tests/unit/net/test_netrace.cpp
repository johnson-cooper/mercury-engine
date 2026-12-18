// The networked race (p2e/netrace.h): a server and scripted clients over an impaired in-process
// link race Sunspur Circuit through the lifecycle of p2e/netmatch.h, with computer drivers in
// the empty seats and players who leave and rejoin in each state. No sockets; the clock is the
// frame count (60 a second). Written for contract C25: what the server decides, what a client
// predicts and what the wire carries.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

#include "../support/check.hpp"
#include "cook.hpp"
#include "p2e/loopback.h"
#include "p2e/netarena.h"
#include "p2e/netrace.h"
#include "project.hpp"

namespace fs = std::filesystem;

namespace {
struct alignas(16) Block { std::uint8_t bytes[16]; };

struct Data {
    std::vector<Block> bytes;
    P2ePak pak{};
    std::uint32_t scene = 0;
};

void load(Data& data)
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-netrace-" + p2e::idToString(p2e::newId()));
    fs::create_directories(dir);
    const p2e::Project project = p2e::createRacingProject(dir, "Sunspur Circuit");
    const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project));
    CHECK(cooked.blockers.empty());
    fs::remove_all(dir);
    data.bytes.assign((cooked.pak.size() + 15) / 16, Block{});
    std::memcpy(data.bytes.data(), cooked.pak.data(), cooked.pak.size());
    CHECK(p2e_pak_open(&data.pak, data.bytes.data(), cooked.pak.size()) == P2E_OK);
    // The first race scene is the project's second scene: the startup scene is the single-player race.
    data.scene = p2e_netrace_scene(&data.pak, 1);
    CHECK(data.scene != P2E_NONE && data.scene != data.pak.header->startup_scene);
    CHECK(p2e_netrace_scene(&data.pak, 2) == P2E_NONE);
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

struct Peer {
    std::vector<Block> arena;
    P2eWorld world{};
    P2eNetRaceClient game{};
    P2eNetClient session{};
    Path up, down;
    P2eUdpEndpoint address{};
    bool active = false;
    unsigned ready = 0;
    std::vector<unsigned> states;
    bool pilot = true; // drives while playing
    float worst_gap = 0.0f; // the largest distance between what it draws of its car and the server's, in play
};

struct Race {
    const Data& data;
    Random random{0x72616365ull};
    std::uint32_t frame = 0;
    unsigned loss = kLoss;
    std::vector<Block> arena;
    P2eNetRaceServer server{};
    P2eNetServer session{};
    std::vector<std::unique_ptr<Peer>> peers;
    std::uint16_t next_port = 7001;
    std::vector<P2eNetRace> history; // what the server sent, by tick / 4, for comparing

    Race(const Data& d, const P2eNetMatchConfig& match, unsigned players, unsigned ai, unsigned grace_ticks)
        : data(d)
    {
        arena.assign((p2e_pak_world_memory(&d.pak) + 15) / 16, Block{});
        std::vector<std::uint32_t> rotation(match.maps, d.scene);
        P2eNetRaceConfig config{};
        config.pak = &d.pak;
        config.arena = arena.data();
        config.arena_size = arena.size() * sizeof(Block);
        config.players = players;
        config.ai = ai;
        config.match = &match;
        config.rotation = rotation.data();
        config.grace_ticks = grace_ticks;
        CHECK(p2e_netrace_server_init(&server, &config) == P2E_OK);
        CHECK(p2e_net_server_init(&session, players, p2e_netrace_fingerprint(&d.pak), 60, 15));
        session.idle_ms = kIdleMs;
    }
    std::uint64_t now() const { return frame * 1000ull / 60; }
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

    Peer* join()
    {
        auto p = std::make_unique<Peer>();
        p->arena.assign(arena.size(), Block{});
        CHECK(p2e_netrace_client_init(&p->game, &p->world, &data.pak, p->arena.data(), p->arena.size() * sizeof(Block),
                                      p2e_behaviours, p2e_behaviour_count) == P2E_OK);
        p->address = {{127, 0, 0, 1}, next_port++};
        CHECK(p2e_net_client_start(&p->session, &kServer, p->address.port * 7919ull, p2e_netrace_fingerprint(&data.pak),
                                   now()));
        p->active = true;
        peers.push_back(std::move(p));
        return peers.back().get();
    }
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
            p2e_netrace_server_slot(&server, i, session.slots[i].established ? session.slots[i].session : 0);
    }
    void publish()
    {
        static P2eNetRace shot;
        CHECK(p2e_netrace_server_snapshot(&server, &shot));
        history.push_back(shot);
        for (unsigned slot = 0; slot < server.players; slot++) {
            if (!session.slots[slot].established) continue;
            Peer* p = peer_of(session.slots[slot].peer);
            if (!p) continue;
            p2e_net_server_send_race(&session, now(), slot, &shot, send, &p->down);
            launch(p->down);
        }
    }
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
        if (p.pilot) p2e_netrace_client_pilot(&p.game, &p.world, &h);
        return h;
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
                    p2e_netrace_server_input(&server, slot, &in);
                }
                launch(p->down);
            });
        }
        p2e_net_server_expire(&session, now());
        sync();
        CHECK(p2e_netrace_server_step(&server) == P2E_OK);
        if (p2e_netrace_server_snapshot_due(&server)) publish();
        for (auto& pp : peers) {
            Peer& p = *pp;
            if (!p.active) continue;
            P2eNetPlayGame g = p2e_netrace_playing(&p.game, &p.world);
            if (p.session.phase == P2E_NET_ESTABLISHED) p2e_netrace_client_slot(&p.game, &p.world, p.session.player_slot);
            land(p.down, [&](const std::vector<std::uint8_t>& d) {
                g.receive(g.self, &p.world, &p.session, now(), &kServer, d.data(), d.size());
            });
            p2e_net_client_poll(&p.session, now(), send, &p.up);
            if (p.game.want_scene != P2E_NONE) {
                CHECK(p2e_world_init(&p.world, &data.pak, p.game.want_scene, p.arena.data(),
                                     p.arena.size() * sizeof(Block)) == P2E_OK);
                CHECK(p2e_netrace_client_entered(&p.game, &p.world) == P2E_OK);
            }
            if (p.game.match.seen && (p.states.empty() || p.states.back() != p.game.match.info.state))
                p.states.push_back(p.game.match.info.state);
            if (p.session.phase == P2E_NET_ESTABLISHED && p.game.link.have_snapshot) {
                const P2eNetInputSample h = held(p);
                p2e_netrace_client_send(&p.game, &p.world, &p.session, now(), &h, send, &p.up);
                p2e_netrace_client_tick(&p.game, &p.world);
                p.world.sound_count = 0;
                /* How far what is drawn of one's own car is from the server's present state. */
                if (state() == P2E_NETMATCH_PLAYING && p.game.known && p.session.player_slot < server.cars) {
                    const P2eVehicleState* mine = p2e_vehicle(&p.world, p.game.entity[p.session.player_slot]);
                    const P2eVehicleState* truth = p2e_vehicle(&server.world, server.entity[p.session.player_slot]);
                    if (mine && truth && p2e_enabled(&server.world, server.entity[p.session.player_slot])) {
                        const float dx = mine->position[0] - truth->position[0], dz = mine->position[2] - truth->position[2];
                        p.worst_gap = std::max(p.worst_gap, std::sqrt(dx * dx + dz * dz));
                    }
                }
            }
            launch(p.up);
        }
    }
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
    const P2eVehicleState& car(unsigned n) const { return *p2e_vehicle(&server.world, server.entity[n]); }
    bool present(unsigned n) const { return p2e_enabled(&server.world, server.entity[n]); }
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
    for (std::size_t i = 0; i + 1 < seen.size(); i++)
        if (seen[i] == a && seen[i + 1] == b) return true;
    return false;
}

// The controls a pad means, and who this game is.
void basics(const Data& data)
{
    P2eInput in{};
    P2eNetRaceControls c{};
    in.buttons = P2E_PAD_CROSS | P2E_PAD_CIRCLE;
    in.left_x = 0.5f;
    p2e_netrace_controls(&in, &c);
    CHECK(c.throttle == 1.0f && c.brake == 0.0f && c.handbrake == 1 && c.steer == 0.5f);
    in.buttons = P2E_PAD_SQUARE | P2E_PAD_LEFT;
    in.left_x = 7.0f;
    p2e_netrace_controls(&in, &c);
    CHECK(c.throttle == 0.0f && c.brake == 1.0f && c.steer == -1.0f && !c.handbrake);
    in.buttons = 0;
    p2e_netrace_controls(&in, &c);
    CHECK(c.steer == 1.0f); /* the stick, clamped */
    in.left_x = NAN;
    p2e_netrace_controls(&in, &c);
    CHECK(c.steer == 0.0f);
    // Another game's peer is refused at the handshake: the profile is in the fingerprint.
    CHECK(p2e_netrace_fingerprint(&data.pak) != 0);
    CHECK(p2e_netrace_fingerprint(&data.pak) != p2e_netarena_fingerprint(&data.pak));
}

// A server of the wrong shape says so.
void bad_configs(const Data& data)
{
    std::vector<Block> arena((p2e_pak_world_memory(&data.pak) + 15) / 16);
    const P2eNetMatchConfig match = config(2, 2, true, 1, 3);
    const std::uint32_t rotation[1] = {data.scene};
    P2eNetRaceServer server{};
    P2eNetRaceConfig c{};
    c.pak = &data.pak;
    c.arena = arena.data();
    c.arena_size = arena.size() * sizeof(Block);
    c.players = 2;
    c.ai = 2;
    c.match = &match;
    c.rotation = rotation;
    CHECK(p2e_netrace_server_init(&server, &c) == P2E_OK);
    c.ai = 3; // five cars
    CHECK(p2e_netrace_server_init(&server, &c) == P2E_ERR_LIMIT);
    c.ai = 0;
    c.players = 5;
    CHECK(p2e_netrace_server_init(&server, &c) == P2E_ERR_LIMIT);
    c.players = 3; // seats of the lifecycle must be the players
    CHECK(p2e_netrace_server_init(&server, &c) == P2E_ERR_LIMIT);
    c.players = 2;
    const std::uint32_t single[1] = {data.pak.header->startup_scene}; // the single-player race is not a networked one
    c.rotation = single;
    CHECK(p2e_netrace_server_init(&server, &c) == P2E_ERR_FORMAT);
}

// The lifecycle of one race, and what the server decides in it.
void race(const Data& data)
{
    Race r(data, config(2, 2, true, 1, 3), 2, 2, 20 * 60);
    P2eNetRaceServer& s = r.server;
    CHECK(r.state() == P2E_NETMATCH_WAITING && s.cars == 4 && s.loads == 1);
    // On the grid, held: no control, nothing moves, and the clock does not run.
    float grid[4][3];
    for (unsigned n = 0; n < 4; n++) {
        CHECK(!r.car(n).control && r.car(n).race_steps == 0);
        std::memcpy(grid[n], r.car(n).position, sizeof grid[n]);
    }
    Peer* a = r.join();
    Peer* b = r.join();
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_READY; }, 5));
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_COUNTDOWN; }, 8));
    r.run(1);
    for (unsigned n = 0; n < 4; n++) {
        CHECK(!r.car(n).control && r.car(n).race_steps == 0);
        CHECK(std::fabs(r.car(n).position[0] - grid[n][0]) < 1e-4f && std::fabs(r.car(n).position[2] - grid[n][2]) < 1e-4f);
    }
    // A pad pushed in the countdown does nothing: the world is not stepped.
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_PLAYING; }, 6));
    r.run(1);
    for (unsigned n = 0; n < 4; n++) CHECK(r.car(n).control && r.car(n).race_steps > 0);
    CHECK(a->game.match.info.state == P2E_NETMATCH_PLAYING || a->game.match.info.state == P2E_NETMATCH_COUNTDOWN);

    // Three laps for all of them, then the results.
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_RESULTS; }, 240));
    const P2eNetRaceResult& result = s.result;
    CHECK(s.results == 1 && result.cars == 4 && !result.timed_out);
    unsigned finished = 0, mask = 0;
    for (unsigned n = 0; n < 4; n++) {
        CHECK(result.car[n].place >= 1 && result.car[n].place <= 4);
        mask |= 1u << (result.car[n].place - 1u);
        finished += result.car[n].finished;
        CHECK(result.car[n].computer == (n >= 2u));
        if (result.car[n].finished) CHECK(result.car[n].laps == 3 && result.car[n].finish_steps > 60 * 20);
    }
    CHECK(mask == 15u && finished >= 1);
    // The pilots drive the people's cars round three laps too, a little behind the computer's.
    CHECK(result.car[0].finished && result.car[1].finished && finished == 4);
    // The order is by finishing time among those that finished, and the finishers come first.
    for (unsigned i = 0; i < 4; i++)
        for (unsigned k = 0; k < 4; k++)
            if (result.car[i].place < result.car[k].place) {
                CHECK(result.car[i].finished || !result.car[k].finished);
                if (result.car[i].finished && result.car[k].finished) CHECK(result.car[i].finish_steps <= result.car[k].finish_steps);
            }
    // Both people drove: every client agrees with the server on the places, and was never far off in play.
    r.run(2);
    for (Peer* p : {a, b}) {
        CHECK(p->game.match.info.state == P2E_NETMATCH_RESULTS);
        for (unsigned n = 0; n < 4; n++) {
            const P2eVehicleState* v = p2e_vehicle(&p->world, p->game.entity[n]);
            CHECK(v && v->place == result.car[n].place && (v->finish_steps != 0) == (result.car[n].finished != 0));
        }
        CHECK(contains(p->states, P2E_NETMATCH_READY, P2E_NETMATCH_COUNTDOWN) &&
              contains(p->states, P2E_NETMATCH_COUNTDOWN, P2E_NETMATCH_PLAYING) &&
              contains(p->states, P2E_NETMATCH_PLAYING, P2E_NETMATCH_RESULTS));
        CHECK(p->game.stats.reconciled > 100 && p->game.stats.commands > 1000);
        /* The prediction ran the same step as the server's: what it drew was close, loss and delay and all. */
        CHECK(p->worst_gap < 6.0f);
        CHECK(p->game.stats.most_replayed <= P2E_NETRACE_REPLAY_MAX);
    }
    // Then the same track again: the world is fresh, everyone is back on the grid.
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_READY; }, 8));
    CHECK(s.loads == 2 && s.match.number == 1);
    for (unsigned n = 0; n < 4; n++) CHECK(r.car(n).lap == 0 && r.car(n).finish_steps == 0 && r.present(n));
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_PLAYING; }, 12));
    r.run(5);
    CHECK(s.match.number == 2 && r.car(0).race_steps > 0 && r.car(0).lap == 0);
}

// Leaves and rejoins in every state.
void leaves(const Data& data)
{
    Race r(data, config(3, 2, true, 1, 3), 3, 1, 8 * 60);
    P2eNetRaceServer& s = r.server;
    CHECK(s.cars == 4);
    // Waiting: a player comes and goes.
    Peer* a = r.join();
    CHECK(r.until([&] { return r.seated() == 1 && a->game.match.seen; }, 5));
    CHECK(a->game.match.seats == 3 && r.state() == P2E_NETMATCH_WAITING);
    Race::leave(a);
    CHECK(r.until([&] { return r.seated() == 0; }, 6));
    CHECK(r.state() == P2E_NETMATCH_WAITING);
    // The ready check keeps waiting for a returning player.
    a = r.join();
    Peer* b = r.join();
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_READY; }, 8));
    Race::leave(b);
    CHECK(r.until([&] { return r.seated() == 1; }, 6));
    CHECK(r.state() == P2E_NETMATCH_WAITING || r.state() == P2E_NETMATCH_READY);
    b = r.join();
    CHECK(r.until([&] { return r.seated() == 2; }, 6));
    // A leave in the countdown stops it.
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_COUNTDOWN; }, 10));
    const std::uint32_t cancelled = s.match.cancelled;
    Race::leave(b);
    CHECK(r.until([&] { return s.match.cancelled == cancelled + 1; }, 8));
    CHECK(r.state() != P2E_NETMATCH_PLAYING && !r.car(0).control);
    b = r.join();
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_PLAYING; }, 30));
    r.run(4);

    // In the race: a leaver's car is held, coasts to a stop, and goes when the seat is freed.
    const unsigned left = b->session.player_slot;
    CHECK(r.car(left).control && r.present(left));
    float before[3];
    std::memcpy(before, r.car(left).position, sizeof before);
    Race::leave(b);
    r.run(2);
    CHECK(r.present(left)); // the seat is held for the rejoin time (3 s here)
    r.run(1);
    {
        const float* at = r.car(left).position;
        CHECK(std::fabs(p2e_vehicle_speed(&s.world, s.entity[left])) < 3.0f || !r.present(left));
        (void)at;
    }
    CHECK(r.until([&] { return !r.present(left); }, 8));
    CHECK(s.out[left]);
    // The other cars race on, and a newcomer takes the free seat and watches: it has no car this race.
    Peer* c = r.join();
    CHECK(r.until([&] { return r.seated() == 2 && c->game.link.have_snapshot; }, 8));
    const unsigned seat = c->session.player_slot;
    CHECK(seat == left && !r.present(seat));
    r.run(1);
    CHECK(!(c->game.ring[c->game.newest].cars[seat].flags & P2E_NET_CAR_ACTIVE));
    CHECK(!p2e_enabled(&c->world, c->game.entity[seat]));
    CHECK(r.state() == P2E_NETMATCH_PLAYING);
    // The race ends by its own rules: the first car home, then a time for the rest.
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_RESULTS; }, 240));
    CHECK(s.result.car[left].out && !s.result.car[left].finished && s.results == 1);
    // In the results a player leaves and another comes; the next race gives that seat a car again.
    Race::leave(a);
    CHECK(r.until([&] { return r.seated() == 1; }, 8));
    Peer* d = r.join();
    CHECK(r.until([&] { return r.seated() == 2; }, 8));
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_COUNTDOWN || r.state() == P2E_NETMATCH_PLAYING; }, 30));
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_PLAYING; }, 10));
    r.run(1);
    for (Peer* p : {c, d}) CHECK(r.present(p->session.player_slot));
    // Everyone gone in the race: it is abandoned and the world is entered afresh.
    const std::uint32_t abandoned = s.match.abandoned;
    Race::leave(c);
    Race::leave(d);
    CHECK(r.until([&] { return s.match.abandoned == abandoned + 1; }, 12));
    CHECK(r.state() == P2E_NETMATCH_WAITING);
    for (unsigned n = 0; n < 4; n++) CHECK(r.car(n).race_steps == 0 && !r.car(n).control);
}

// A snapshot says what the server says of the world, to the byte the wire holds.
void snapshot(const Data& data)
{
    Race r(data, config(2, 2, false, 1, 2), 2, 2, 600);
    Peer* a = r.join();
    r.join();
    CHECK(r.until([&] { return r.state() == P2E_NETMATCH_PLAYING; }, 12));
    r.run(3);
    P2eNetRace shot{};
    CHECK(p2e_netrace_server_snapshot(&r.server, &shot));
    CHECK(shot.car_count == 4 && shot.laps == 3 && shot.match.state == P2E_NETMATCH_PLAYING && shot.match.seats == 2);
    for (unsigned n = 0; n < 4; n++) {
        CHECK(shot.cars[n].flags & P2E_NET_CAR_ACTIVE);
        CHECK(((shot.cars[n].flags & P2E_NET_CAR_COMPUTER) != 0) == (n >= 2u));
        CHECK(shot.cars[n].place >= 1 && shot.cars[n].place <= 4);
    }
    P2eNetPacket packet{};
    std::uint8_t bytes[P2E_NET_MAX_BYTES];
    packet.kind = P2E_NET_RACE_SNAPSHOT;
    packet.session = 5;
    packet.game.race = shot;
    const std::size_t size = p2e_net_encode(&packet, bytes, sizeof bytes);
    CHECK(size == 238);
    P2eNetPacket back{};
    CHECK(p2e_net_decode(&back, bytes, size));
    CHECK(back.game.race.cars[1].position[0] == shot.cars[1].position[0] && back.game.race.cars[3].yaw == shot.cars[3].yaw);
    (void)a;
}
} // namespace

int main()
{
    Data data;
    load(data);
    basics(data);
    bad_configs(data);
    snapshot(data);
    race(data);
    leaves(data);
    return checkResult();
}
