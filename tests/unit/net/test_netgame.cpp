// The game layer and the whole session over the bounded in-process transport,
// with seeded loss, duplication and reordering. No sockets, no clocks.
//   p2e_netgame_tests               run the tests
//   p2e_netgame_tests --pak <path>  write the two-actor PAK the loopback test plays
#include <algorithm>
#include <filesystem>
#include <memory>

#include "../support/check.hpp"
#include "cook.hpp"
#include "p2e/loopback.h"
#include "p2e/netgame.h"
#include "p2e/session.h"
#include "package.hpp"
#include "project.hpp"

namespace fs = std::filesystem;

namespace {

// The second actor's authored ID in each of the platformer template's two levels.
constexpr std::uint64_t kSecond[2] = {0x12345678abcdef01ull, 0x12345678abcdef02ull};

std::vector<std::uint8_t> cookTwoActors()
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-netgame-" + p2e::idToString(p2e::newId()));
    fs::create_directories(dir);
    const p2e::Project project = p2e::createPlatformerProject(dir, "Netgame");
    const std::string paths[2] = {project.startupScene, "scenes/level2.p2scene"};
    for (int level = 0; level < 2; level++) {
        p2e::Scene scene = p2e::loadScene(project, paths[level]);
        const auto player = std::find_if(scene.entities.begin(), scene.entities.end(),
                                         [](const auto& e) { return !!e.player; });
        p2e::Entity second;
        second.name = "Second";
        second.id = kSecond[level];
        second.transform2d = p2e::Transform2D{{160, 337}};
        second.sprite = player->sprite;
        second.sprite->color = {64, 255, 128, 255};
        second.animation = player->animation;
        scene.entities.push_back(second);
        p2e::saveScene(project, scene, paths[level]);
    }
    const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project));
    CHECK(cooked.blockers.empty());
    fs::remove_all(dir);
    return cooked.pak;
}

struct Data {
    std::vector<Block> bytes;
    P2ePak pak{};
    std::size_t arenaBytes = 0;
    std::uint32_t otherScene = P2E_NONE;

    explicit Data(const std::vector<std::uint8_t>& cooked) : bytes(aligned(cooked))
    {
        CHECK(p2e_pak_open(&pak, bytes.data(), cooked.size()) == P2E_OK);
        arenaBytes = p2e_pak_world_memory(&pak);
        for (std::uint32_t i = 0; i < pak.header->asset_count; i++)
            if (pak.entries[i].type == P2E_ASSET_SCENE && i != pak.header->startup_scene) otherScene = i;
        CHECK(otherScene != P2E_NONE);
    }
    std::vector<Block> arena(int fill = 0) const
    {
        std::vector<Block> out(arenaBytes / sizeof(Block));
        std::memset(out.data(), fill, out.size() * sizeof(Block));
        return out;
    }
};

struct Server {
    std::vector<Block> arena;
    P2eNetGameServer game;

    Server(const Data& data, std::uint32_t ids = 2, int fill = 0) : arena(data.arena(fill))
    {
        std::memset(&game, fill, sizeof game);
        const P2eNetGameConfig config = {&data.pak, arena.data(), arena.size() * sizeof(Block), kSecond, ids, nullptr, 0};
        CHECK(p2e_netgame_server_init(&game, &config) == P2E_OK);
    }
    void step()
    {
        CHECK(p2e_netgame_server_step(&game) == P2E_OK);
    }
    void input(unsigned slot, std::uint32_t tick, std::uint16_t buttons, unsigned count = 1)
    {
        P2eNetInput in{};
        in.newest_tick = tick;
        in.count = static_cast<std::uint8_t>(count);
        for (unsigned i = 0; i < count && i < P2E_NET_INPUT_HISTORY; i++) in.samples[i].buttons = buttons;
        p2e_netgame_server_input(&game, slot, &in);
    }
    std::uint32_t held(unsigned slot) const { return game.actors.slots[slot].input.buttons; }
    std::uint32_t pressed(unsigned slot) const { return game.actors.slots[slot].pressed; }
    P2eNetSnapshot snapshot() const
    {
        P2eNetSnapshot s{};
        CHECK(p2e_netgame_server_snapshot(&game, &s));
        return s;
    }
};

struct Client {
    std::vector<Block> arena;
    P2eWorld world{};
    P2eNetGameClient game{};

    explicit Client(const Data& data) : arena(data.arena())
    {
        CHECK(p2e_netgame_client_init(&game, &world, &data.pak, arena.data(),
                                     arena.size() * sizeof(Block), kSecond, 2) == P2E_OK);
    }
};

/* --- Directed server cases ------------------------------------------------ */

void serverStart(const Data& data)
{
    std::vector<Block> arena = data.arena();
    P2eNetGameConfig config = {&data.pak, arena.data(), arena.size() * sizeof(Block), kSecond, 2, nullptr, 0};
    auto game = std::make_unique<P2eNetGameServer>();
    config.arena_size = p2e_world_memory(&data.pak, data.pak.header->startup_scene) - 1;
    CHECK(p2e_netgame_server_init(game.get(), &config) == P2E_ERR_MEMORY);
    CHECK(p2e_netgame_server_step(game.get()) == P2E_ERR_MEMORY && !game->tick);
    config.arena_size = arena.size() * sizeof(Block);
    config.actor_id_count = 0;
    CHECK(p2e_netgame_server_init(game.get(), &config) == P2E_ERR_FORMAT);
    config.actor_id_count = P2E_NETGAME_ACTOR_IDS + 1;
    CHECK(p2e_netgame_server_init(game.get(), &config) == P2E_ERR_LIMIT);
    config.actor_ids = kSecond + 1; // the other level's actor is not in this one
    config.actor_id_count = 1;
    CHECK(p2e_netgame_server_init(game.get(), &config) == P2E_ERR_FORMAT);
    P2eNetSnapshot s{};
    CHECK(!p2e_netgame_server_snapshot(game.get(), &s) && !p2e_netgame_server_snapshot_due(game.get()));

    // FNV-1a-64 of the profile name and the content hash, little-endian.
    std::uint64_t hash = 14695981039346656037ull;
    for (const char* c = "MERCURY-2D-1"; *c; c++) hash = (hash ^ static_cast<std::uint8_t>(*c)) * 1099511628211ull;
    for (int i = 0; i < 8; i++)
        hash = (hash ^ static_cast<std::uint8_t>(data.pak.header->content_hash >> (8 * i))) * 1099511628211ull;
    CHECK(p2e_netgame_fingerprint(&data.pak) == hash);
}

void serverWindow(const Data& data, std::uint32_t start)
{
    Server s(data);
    auto& g = s.game;
    g.tick = start; // as if it had been running
    p2e_netgame_server_slot(&g, 0, 100);
    const auto& count = g.slots[0].count;
    s.input(0, start - 1u, P2E_PAD_LEFT);
    s.input(0, start + P2E_NETGAME_WINDOW, P2E_PAD_LEFT);
    s.input(0, start + 0x80000000u, P2E_PAD_LEFT);
    s.input(0, start + 0x7fffffffu, P2E_PAD_LEFT);
    CHECK(count.old == 2 && count.early == 2 && !count.accepted && !g.slots[0].queued);
    s.input(0, start + P2E_NETGAME_WINDOW - 1u, P2E_PAD_UP);
    s.input(0, start + 3u, P2E_PAD_RIGHT, 4); // ticks start + 3 down to start
    CHECK(count.accepted == 5);
    s.input(0, start + 3u, P2E_PAD_LEFT, 4); // the first command for a tick wins
    CHECK(count.duplicate == 4 && count.accepted == 5);
    for (int i = 0; i < 4; i++) {
        s.step();
        CHECK(s.held(0) == P2E_PAD_RIGHT && !s.held(1));
    }
    CHECK(g.tick == start + 4u && count.applied == 4 && !count.repeated);
    for (std::uint32_t i = 4; i < P2E_NETGAME_WINDOW; i++) s.step();
    CHECK(s.held(0) == P2E_PAD_UP && count.applied == 5);
    CHECK(!g.slots[0].queued);

    // Refused outright: no holder, no such slot, no samples, too many.
    s.input(1, g.tick, P2E_PAD_LEFT);
    s.input(2, g.tick, P2E_PAD_LEFT);
    s.input(0, g.tick, P2E_PAD_LEFT, 0);
    s.input(0, g.tick, P2E_PAD_LEFT, 5);
    CHECK(!g.slots[0].queued && !g.slots[1].queued && !g.slots[1].count.accepted);
}

void serverGaps(const Data& data)
{
    Server s(data);
    auto& g = s.game;
    const auto& count = g.slots[0].count;
    const std::uint16_t buttons = P2E_PAD_RIGHT | P2E_PAD_CROSS;
    p2e_netgame_server_slot(&g, 0, 100);
    for (int i = 0; i < 3; i++) s.step(); // nothing sent yet: neutral, not counted
    CHECK(!s.held(0) && !count.repeated && !count.neutral);
    s.input(0, g.tick, buttons);
    s.step();
    CHECK(s.held(0) == buttons && s.pressed(0) == buttons);
    // A held button does not press again across a gap of up to 15 ticks.
    for (unsigned i = 0; i < P2E_NETGAME_REPEAT_TICKS; i++) {
        s.step();
        CHECK(s.held(0) == buttons && !s.pressed(0));
    }
    s.input(0, g.tick, buttons);
    s.step();
    CHECK(s.held(0) == buttons && !s.pressed(0));
    CHECK(count.repeated == 15 && !count.neutral && count.applied == 2);
    for (unsigned i = 0; i < P2E_NETGAME_REPEAT_TICKS; i++) s.step();
    CHECK(s.held(0) == buttons);
    for (int i = 0; i < 40; i++) {
        s.step();
        CHECK(!s.held(0) && !s.pressed(0));
    }
    CHECK(count.repeated == 30 && count.neutral == 40);
    s.input(0, g.tick, buttons); // after a real release it is a new press
    s.step();
    CHECK(s.pressed(0) == buttons);

    // The same holder keeps its queue; another one starts empty and neutral.
    s.input(0, g.tick + 5u, P2E_PAD_LEFT);
    p2e_netgame_server_slot(&g, 0, 100);
    CHECK(g.slots[0].queued);
    p2e_netgame_server_slot(&g, 0, 0);
    CHECK(!g.slots[0].queued);
    s.step();
    CHECK(!s.held(0));
    p2e_netgame_server_slot(&g, 0, 101);
    for (int i = 0; i < 8; i++) {
        s.step();
        CHECK(!s.held(0));
    }
    s.input(0, g.tick, P2E_PAD_LEFT);
    s.step();
    CHECK(s.held(0) == P2E_PAD_LEFT && s.pressed(0) == P2E_PAD_LEFT);
    p2e_netgame_server_slot(&g, 2, 5); // ignored
}

void serverSnapshots(const Data& data)
{
    Server s(data);
    for (std::uint32_t i = 1; i <= 12; i++) {
        s.step();
        CHECK(p2e_netgame_server_snapshot_due(&s.game) == (i % 4 == 0));
        const P2eNetSnapshot shot = s.snapshot();
        CHECK(shot.next_tick == i && shot.scene_id == data.pak.entries[data.pak.header->startup_scene].asset_id);
        CHECK(shot.actors[1].entity_id == kSecond[0] && shot.actors[0].entity_id != kSecond[0]);
        CHECK(shot.actors[0].x == 80 * 256 && shot.actors[1].x == 160 * 256);
    }
}

void sceneChange(const Data& data)
{
    Server s(data);
    Client c(data);
    p2e_netgame_server_slot(&s.game, 0, 1);
    s.input(0, 0, P2E_PAD_CROSS);
    s.step();
    const P2eNetSnapshot before = s.snapshot();
    CHECK(p2e_netgame_client_snapshot(&c.game, &before));
    p2e_load_scene(&s.game.world, data.otherScene);
    // Hold through the fade and the change.
    for (int i = 0; i < 200 && !s.game.scene_changes; i++) {
        s.input(0, s.game.tick, P2E_PAD_CROSS);
        s.step();
    }
    CHECK(s.game.scene_changes == 1 && s.game.world.scene_entry == data.otherScene);
    s.input(0, s.game.tick, P2E_PAD_CROSS);
    s.step();
    CHECK(s.held(0) == P2E_PAD_CROSS && !s.pressed(0)); // not a new press in the new scene
    const P2eNetSnapshot after = s.snapshot();
    CHECK(after.scene_id == data.pak.entries[data.otherScene].asset_id && after.next_tick == s.game.tick);
    CHECK(after.next_tick > before.next_tick && after.actors[1].entity_id == kSecond[1]);
    P2eNetSnapshot wrong = after;
    wrong.actors[1].entity_id = before.actors[1].entity_id;
    CHECK(!p2e_netgame_client_snapshot(&c.game, &wrong));
    CHECK(c.game.status == P2E_NETGAME_RUNNING && c.game.mismatched == 1);
    wrong = after;
    for (std::uint32_t entity = 0; entity < p2e_entity_count(&s.game.world); ++entity) {
        const auto id = p2e_pak_entity_id(&data.pak, data.otherScene, entity);
        if (id == after.actors[0].entity_id || id == after.actors[1].entity_id) continue;
        wrong.actors[0].entity_id = id;
        break;
    }
    CHECK(wrong.actors[0].entity_id != after.actors[0].entity_id);
    CHECK(!p2e_netgame_client_snapshot(&c.game, &wrong));
    CHECK(c.game.status == P2E_NETGAME_RUNNING && c.game.mismatched == 2);
    wrong = after;
    std::swap(wrong.actors[0].entity_id, wrong.actors[1].entity_id);
    CHECK(!p2e_netgame_client_snapshot(&c.game, &wrong));
    CHECK(c.game.status == P2E_NETGAME_RUNNING && c.game.mismatched == 3);
    CHECK(c.game.next_tick == before.next_tick && c.game.accepted == 1);
    CHECK(!p2e_netgame_client_snapshot(&c.game, &after));
    CHECK(c.game.status == P2E_NETGAME_SCENE_CHANGED);
    P2eNetInputSample held{};
    P2eNetInput in{};
    CHECK(!p2e_netgame_client_input(&c.game, &held, &in) && !in.count);
    CHECK(!p2e_netgame_client_snapshot(&c.game, &before));

    // A scene with none of the named actors stops the server, for good.
    Server one(data, 1);
    p2e_load_scene(&one.game.world, data.otherScene);
    P2eResult result = P2E_OK;
    for (int i = 0; i < 200 && result == P2E_OK; i++) result = p2e_netgame_server_step(&one.game);
    CHECK(result == P2E_ERR_FORMAT && !one.game.scene_changes);
    const std::uint32_t tick = one.game.tick;
    CHECK(p2e_netgame_server_step(&one.game) == P2E_ERR_FORMAT && one.game.tick == tick);
    P2eNetSnapshot shot{};
    CHECK(!p2e_netgame_server_snapshot(&one.game, &shot));
}

/* --- Directed client cases ------------------------------------------------ */

void clientRules(const Data& data)
{
    Server s(data);
    Client c(data);
    auto& g = c.game;
    P2eNetInputSample held{};
    P2eNetInput in{};
    CHECK(!p2e_netgame_client_input(&g, &held, &in) && !p2e_netgame_client_apply(&g, &c.world));
    s.step();
    P2eNetSnapshot shot = s.snapshot();
    shot.next_tick = UINT32_MAX - 1u;
    shot.actors[0].x = -256 * 3 - 128;
    CHECK(p2e_netgame_client_snapshot(&g, &shot) && g.accepted == 1 && !g.resyncs);
    CHECK(p2e_netgame_client_apply(&g, &c.world));
    CHECK(c.world.entities[g.entities[0]].position[0] == -3.5f && c.world.matrices[g.entities[0]].m[12] == -3.5f);
    CHECK(c.world.entities[g.entities[1]].position[0] == 160.0f);

    CHECK(!p2e_netgame_client_snapshot(&g, &shot)); // the same again
    --shot.next_tick;
    CHECK(!p2e_netgame_client_snapshot(&g, &shot)); // older
    shot.next_tick = g.next_tick + 0x80000000u;
    CHECK(!p2e_netgame_client_snapshot(&g, &shot) && g.stale == 3);
    shot.next_tick = 2; // newer, across the wrap
    CHECK(p2e_netgame_client_snapshot(&g, &shot) && g.accepted == 2);

    ++shot.next_tick;
    P2eNetSnapshot wrong = shot;
    wrong.scene_id ^= 1;
    CHECK(!p2e_netgame_client_snapshot(&g, &wrong));
    wrong = shot;
    wrong.actors[1].entity_id = kSecond[1];
    CHECK(!p2e_netgame_client_snapshot(&g, &wrong));
    wrong = shot;
    std::swap(wrong.actors[0].entity_id, wrong.actors[1].entity_id);
    CHECK(!p2e_netgame_client_snapshot(&g, &wrong));
    CHECK(g.mismatched == 3 && g.next_tick == 2 && g.status == P2E_NETGAME_RUNNING);

    // Commands aim ahead of the snapshot, with up to three earlier samples.
    for (std::uint16_t i = 0; i < 6; i++) {
        held.buttons = static_cast<std::uint16_t>(P2E_PAD_UP << i);
        CHECK(p2e_netgame_client_input(&g, &held, &in));
        CHECK(in.count == std::min(i + 1, 4));
        for (unsigned k = 0; k < in.count; k++) CHECK(in.samples[k].buttons == (P2E_PAD_UP << (i - k)));
        for (unsigned k = in.count; k < 4; k++) CHECK(!in.samples[k].buttons);
    }
    // From LEAD to 2 * LEAD + 4 ahead of a snapshot the command clock runs on.
    std::uint32_t tick = in.newest_tick + 1u; // of the next command
    const std::uint32_t moved = g.resyncs;
    const auto offer = [&](std::uint32_t ahead) {
        shot.next_tick = tick - ahead;
        CHECK(p2e_netgame_client_snapshot(&g, &shot));
    };
    const auto send = [&](int count) {
        for (int i = 0; i < count; i++) {
            CHECK(p2e_netgame_client_input(&g, &held, &in) && in.newest_tick == tick);
            tick++;
        }
    };
    offer(P2E_NETGAME_LEAD_MIN);
    send(20);
    offer(2 * P2E_NETGAME_LEAD_MIN + 4);
    send(1);
    CHECK(g.resyncs == moved);
    // One tick short, too far ahead, or overtaken: retarget in either direction.
    const std::uint32_t cases[3] = {P2E_NETGAME_LEAD_MIN - 1u, 2 * P2E_NETGAME_LEAD_MIN + 5, 0u - 40u};
    for (unsigned i = 0; i < 3; i++) {
        send(17);
        const std::uint16_t prior[] = {P2E_PAD_LEFT, P2E_PAD_RIGHT, P2E_PAD_CROSS};
        for (const auto buttons : prior) {
            held.buttons = buttons;
            send(1);
        }
        CHECK(in.count == 4 && in.samples[0].buttons == P2E_PAD_CROSS);
        offer(cases[i]);
        CHECK(g.resyncs == moved + i + 1u);
        tick = shot.next_tick + P2E_NETGAME_LEAD_MIN;
        held.buttons = 0; // release CROSS on the new timeline
        send(1);
        CHECK(in.count == 1 && !in.samples[0].buttons);
        for (unsigned k = 1; k < 4; ++k) CHECK(!in.samples[k].buttons);
        held.buttons = P2E_PAD_UP;
        send(1);
        CHECK(in.count == 2 && in.samples[0].buttons == P2E_PAD_UP && !in.samples[1].buttons);
    }
}

/* --- The whole path over an impaired in-process transport ------------------ */

struct Impairment {
    std::uint64_t seed;
    unsigned loss, duplicate, jitter; // percent, percent, extra ticks of delay
    unsigned delay = 1;              // fixed ticks each way
};

struct Random {
    std::uint64_t x;
    std::uint32_t next()
    {
        x ^= x >> 12, x ^= x << 25, x ^= x >> 27;
        return static_cast<std::uint32_t>((x * 2685821657736338717ull) >> 32);
    }
};

const P2eUdpEndpoint kServer = {{127, 0, 0, 1}, 7000};
P2eUdpEndpoint clientEndpoint(unsigned i) { return {{127, 0, 0, 1}, static_cast<std::uint16_t>(7001 + i)}; }

// One direction: the bounded queue takes each send, and is drained at once into
// the air, where datagrams are lost, copied and delayed.
struct Path {
    P2eNetQueue queue{};
    struct Flying {
        std::uint32_t due;
        std::vector<std::uint8_t> bytes;
    };
    std::vector<Flying> air;
};

struct Net {
    Impairment with;
    Random random;
    std::uint32_t frame = 0, lost = 0, duplicated = 0;
    std::uint64_t bytes = 0;

    explicit Net(const Impairment& i) : with(i), random{i.seed * 0x9e3779b97f4a7c15ull + 1} {}
    static int send(void* context, const P2eUdpEndpoint*, const std::uint8_t* data, std::size_t length)
    {
        CHECK(p2e_net_send(&static_cast<Path*>(context)->queue, data, length) == P2E_NET_OK);
        return 1;
    }
    void launch(Path& path)
    {
        std::uint8_t data[P2E_NET_MAX_BYTES];
        std::size_t length = 0;
        while (p2e_net_receive(&path.queue, data, sizeof data, &length) == P2E_NET_OK) {
            bytes += length;
            if (random.next() % 100 < with.loss) {
                lost++;
                continue;
            }
            int copies = 1;
            if (random.next() % 100 < with.duplicate) copies = 2, duplicated++;
            while (copies--)
                path.air.push_back({frame + with.delay + random.next() % (with.jitter + 1), {data, data + length}});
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
};

struct Peer {
    std::unique_ptr<Client> game;
    P2eNetClient session{};
    Path up, down;
    bool present = false;
    std::uint32_t frames = 0;
};

struct Match {
    const Data& data;
    Net net;
    Server server;
    P2eNetServer session{};
    Peer peers[2];
    std::uint64_t nonce = 1;
    bool started = false, stepping = true, adaptive = true;
    std::vector<std::int32_t> trace;

    Match(const Data& d, const Impairment& i, int fill = 0) : data(d), net(i), server(d, 2, fill)
    {
        CHECK(p2e_net_server_init(&session, 2, p2e_netgame_fingerprint(&d.pak), 60, 15));
    }
    std::uint64_t now() const { return net.frame * 1000ull / 60; }
    void join(unsigned i)
    {
        Peer& p = peers[i];
        p.game = std::make_unique<Client>(data);
        p.present = true;
        p.frames = 0;
        p.up = Path{};
        p.down = Path{};
        CHECK(p2e_net_client_start(&p.session, &kServer, nonce++, p2e_netgame_fingerprint(&data.pak), now()));
    }
    void syncSlots()
    {
        for (unsigned i = 0; i < 2; i++)
            p2e_netgame_server_slot(&server.game, i, session.slots[i].established ? session.slots[i].session : 0);
    }
    // Replies go down the path of the peer whose endpoint the datagram came from.
    void serverTake(unsigned i, const std::vector<std::uint8_t>& d)
    {
        const P2eUdpEndpoint from = clientEndpoint(i);
        P2eNetInput in{};
        unsigned slot = 0;
        if (p2e_net_server_receive_input(&session, now(), server.game.tick, &from, d.data(), d.size(),
                                         Net::send, &peers[i].down, &slot, &in) == P2E_NET_DELIVERED) {
            syncSlots();
            p2e_netgame_server_input(&server.game, slot, &in);
        }
        net.launch(peers[i].down);
    }
    void publish()
    {
        const P2eNetSnapshot shot = server.snapshot();
        for (unsigned slot = 0; slot < 2; slot++) {
            if (!session.slots[slot].established) continue;
            const unsigned i = session.slots[slot].peer.port - 7001u;
            p2e_net_server_send(&session, now(), slot, &shot, Net::send, &peers[i].down);
            net.launch(peers[i].down);
        }
    }
    // Held buttons of a player for one of its own ticks; idle in the last part.
    static P2eNetInputSample script(unsigned i, std::uint32_t frame)
    {
        P2eNetInputSample held{};
        const std::uint32_t at = (frame + i * 23) % 120;
        if (at < 45) held.buttons = i ? P2E_PAD_LEFT : P2E_PAD_RIGHT;
        else if (at >= 60 && at < 80) held.left_x = static_cast<std::int16_t>(i ? 20000 : -20000);
        if (at >= 30 && at < 38) held.buttons |= P2E_PAD_CROSS;
        return held;
    }
    void frame()
    {
        net.frame++;
        for (unsigned i = 0; i < 2; i++) net.land(peers[i].up, [&](const auto& d) { serverTake(i, d); });
        p2e_net_server_expire(&session, now());
        syncSlots();
        for (unsigned i = 0; i < 2; i++) {
            Peer& p = peers[i];
            net.land(p.down, [&](const auto& d) {
                P2eNetSnapshot shot{};
                if (!p.present) return;
                if (p2e_net_client_receive_snapshot(&p.session, now(), &kServer, d.data(), d.size(), &shot) !=
                    P2E_NET_DELIVERED) return;
                if (!p.game->game.have_snapshot && !shot.next_tick) return;
                p2e_netgame_client_snapshot_acked(&p.game->game, &shot, adaptive ? &p.session.snapshot_ack : nullptr);
            });
            if (!p.present) continue;
            p2e_net_client_poll(&p.session, now(), Net::send, &p.up);
            if (stepping && p.session.phase == P2E_NET_ESTABLISHED && p.game->game.have_snapshot) {
                const P2eNetInputSample held = script(i, p.frames);
                p2e_netgame_client_send(&p.game->game, &p.session, now(), &held, Net::send, &p.up);
                ++p.frames;
            }
            net.launch(p.up);
            if (!net.with.delay) net.land(p.up, [&](const auto& d) { serverTake(i, d); });
        }
        if (!started) started = session.slots[0].established && session.slots[1].established;
        if (started && stepping) {
            server.step();
            const P2eNetSnapshot shot = server.snapshot();
            for (const auto& a : shot.actors) trace.push_back(a.x), trace.push_back(a.y);
            if (p2e_netgame_server_snapshot_due(&server.game)) publish();
        } else if (net.frame % P2E_NETGAME_SNAPSHOT_TICKS == 0) {
            publish();
        }
    }
    // Play, then hold the last state on offer until the clients have it.
    void run(std::uint32_t ticks)
    {
        stepping = true;
        for (int guard = 0; server.game.tick < ticks && guard < 100000; guard++) frame();
        CHECK(server.game.tick == ticks);
        stepping = false;
        for (int i = 0; i < 120; i++) frame();
        for (const auto& p : peers) {
            trace.push_back(static_cast<std::int32_t>(p.game->game.accepted));
            trace.push_back(static_cast<std::int32_t>(p.game->game.stale));
            trace.push_back(p.game->game.rtt_ticks);
        }
        for (const auto& s : server.game.slots) {
            const auto& c = s.count;
            for (std::uint32_t v : {c.accepted, c.duplicate, c.old, c.early, c.applied, c.repeated, c.neutral})
                trace.push_back(static_cast<std::int32_t>(v));
        }
        trace.push_back(static_cast<std::int32_t>(net.lost));
        trace.push_back(static_cast<std::int32_t>(net.duplicated));
    }
    void agree()
    {
        const P2eNetSnapshot shot = server.snapshot();
        for (auto& p : peers) {
            const auto& g = p.game->game;
            CHECK(g.have_snapshot && g.next_tick == server.game.tick && !g.mismatched);
            for (unsigned a = 0; a < 2; a++)
                CHECK(g.position[a][0] == shot.actors[a].x && g.position[a][1] == shot.actors[a].y);
        }
    }
};

void play(const Data& data)
{
    const Impairment rough = {1234, 10, 5, 3};
    Match a(data, rough), b(data, rough, 0xa5), other(data, {99, 10, 5, 3}), baseline(data, rough);
    baseline.adaptive = false;
    for (Match* m : {&a, &b, &other, &baseline}) {
        m->join(0);
        m->join(1);
        m->run(600);
        m->agree();
    }
    CHECK(a.trace == b.trace); // one seed, one trace, whatever was in memory
    CHECK(a.trace != other.trace);
    const P2eNetSnapshot shot = a.server.snapshot();
    CHECK(shot.actors[0].x != 80 * 256 && shot.actors[1].x != 160 * 256);
    for (unsigned i = 0; i < P2E_NETGAME_PLAYERS; ++i) {
        const auto& s = a.server.game.slots[i];
        const auto& fixed = baseline.server.game.slots[i].count;
        CHECK(s.count.applied >= fixed.applied && s.count.duplicate > 0);
        CHECK(s.count.repeated + s.count.neutral <= fixed.repeated + fixed.neutral);
        std::printf("impaired: applied %u (fixed %u) repeated %u neutral %u accepted %u duplicate %u old %u early %u\n",
                    s.count.applied, fixed.applied, s.count.repeated, s.count.neutral, s.count.accepted, s.count.duplicate,
                    s.count.old, s.count.early);
    }
    CHECK(a.net.lost > 0 && a.net.duplicated > 0 && a.peers[0].game->game.stale + a.peers[1].game->game.stale > 0);

    // Heavy loss: ticks go missing and are filled, and the two still agree.
    // The handshake has bounded retries of its own, so the loss starts after it.
    Match heavy(data, {7, 0, 0, 0});
    heavy.join(0);
    heavy.join(1);
    for (int i = 0; i < 30; i++) heavy.frame();
    CHECK(heavy.started);
    heavy.net.with = {7, 60, 5, 4};
    heavy.run(1200);
    heavy.agree();
    CHECK(heavy.server.game.slots[0].count.repeated > 0);
    std::printf("60%% loss: repeated %u + %u, neutral %u + %u, lost datagrams %u\n",
                heavy.server.game.slots[0].count.repeated, heavy.server.game.slots[1].count.repeated,
                heavy.server.game.slots[0].count.neutral, heavy.server.game.slots[1].count.neutral,
                heavy.net.lost);
}

void latency(const Data& data)
{
    constexpr unsigned settle = 120, measure = 200;
    const auto advance = [](Match& m, unsigned ticks) {
        for (unsigned i = 0; i < ticks; ++i) m.frame();
    };
    const auto check = [&](Match& m, const char* phase) {
        for (unsigned i = 0; i < 360; ++i) {
            if (m.peers[0].game->game.have_snapshot && m.peers[1].game->game.have_snapshot) break;
            m.frame();
        }
        CHECK(m.peers[0].game->game.have_snapshot && m.peers[1].game->game.have_snapshot);
        advance(m, settle);
        CHECK(m.started);
        const auto before0 = m.server.game.slots[0].count;
        const auto before1 = m.server.game.slots[1].count;
        advance(m, measure);
        const auto& after0 = m.server.game.slots[0].count;
        const auto& after1 = m.server.game.slots[1].count;
        const unsigned applied0 = after0.applied - before0.applied;
        const unsigned applied1 = after1.applied - before1.applied;
        std::printf("%s %u+%u ticks: applied %u + %u of %u, RTT %u + %u\n",
                    phase, m.net.with.delay, m.net.with.delay, applied0, applied1, measure,
                    m.peers[0].game->game.rtt_ticks, m.peers[1].game->game.rtt_ticks);
        CHECK(applied0 * 100u >= measure * 99u && applied1 * 100u >= measure * 99u);
        CHECK(after0.early == before0.early && after1.early == before1.early);
        const unsigned expected = m.net.with.delay ? m.net.with.delay * 2u : 1u;
        for (const auto& p : m.peers) CHECK(p.game->game.rtt_ticks == expected);
    };

    for (unsigned delay = 0; delay <= P2E_NETGAME_RTT_MAX / 2u; ++delay) {
        Match m(data, {1234, 0, 0, 0, delay});
        m.join(0);
        m.join(1);
        check(m, "constant");
    }

    Match step(data, {1234, 0, 0, 0, 1});
    step.join(0);
    step.join(1);
    check(step, "before step");
    step.net.with.delay = P2E_NETGAME_RTT_MAX / 2u;
    check(step, "step up");
    step.net.with.delay = 1;
    check(step, "step down");

    Match over(data, {1234, 0, 0, 0, 30});
    over.join(0);
    over.join(1);
    advance(over, 360);
    for (unsigned i = 0; i < P2E_NETGAME_PLAYERS; ++i) {
        const auto& g = over.peers[i].game->game;
        const auto& count = over.server.game.slots[i].count;
        CHECK(g.rtt_ticks == P2E_NETGAME_RTT_MAX && g.rtt_limited > 0);
        CHECK(count.old > 0 && count.applied == 0 && count.early == 0);
    }
}

// A player who disappears leaves a neutral slot that another can take.
void rejoin(const Data& data)
{
    Match m(data, {5, 0, 0, 0});
    m.join(0);
    m.join(1);
    for (int i = 0; i < 60; i++) m.frame();
    const std::uint32_t session = m.session.slots[1].session;
    CHECK(session && m.peers[1].session.player_slot == 1 && m.server.game.slots[1].session == session);
    m.peers[1].present = false;
    for (int i = 0; i < 120; i++) m.frame();
    CHECK(!m.server.held(1) && m.server.game.slots[1].session == session); // silent, not yet gone
    for (unsigned i = 0; i < P2E_NET_IDLE_MS * 60 / 1000; i++) m.frame();
    CHECK(!m.session.slots[1].session && !m.server.game.slots[1].session && !m.server.held(1));
    CHECK(m.session.slots[0].established);
    const std::uint32_t applied = m.server.game.slots[1].count.applied;
    m.join(1);
    for (int i = 0; i < 90; i++) m.frame();
    CHECK(m.peers[1].session.player_slot == 1 && m.server.game.slots[1].session != session);
    CHECK(m.server.game.slots[1].session && m.server.game.slots[1].count.applied > applied + 30);
}

} // namespace

int main(int argc, char** argv)
{
    try {
        const std::vector<std::uint8_t> cooked = cookTwoActors();
        if (argc == 3 && !std::strcmp(argv[1], "--pak")) {
            p2e::writeFileAtomic(argv[2], std::string(cooked.begin(), cooked.end()));
            return checkResult();
        }
        const Data data(cooked);
        serverStart(data);
        serverWindow(data, 0);
        serverWindow(data, UINT32_MAX - 2u);
        serverGaps(data);
        serverSnapshots(data);
        sceneChange(data);
        clientRules(data);
        play(data);
        latency(data);
        rejoin(data);
        std::printf("state bytes: slot %zu + %zu, server %zu + %zu, client %zu + %zu, arena %zu\n",
                    sizeof(P2eNetSlot), sizeof(P2eNetGameSlot), sizeof(P2eNetServer), sizeof(P2eNetGameServer),
                    sizeof(P2eNetClient), sizeof(P2eNetGameClient), data.arenaBytes);
    } catch (const std::exception& e) {
        std::printf("FAIL: %s\n", e.what());
        return 1;
    }
    return checkResult();
}
