// The console client's states (p2e/netplay.h): first against a fake network,
// then two of them against the arena server over an impaired in-process link,
// to a result, through a server that stops and returns and a link that drops.
// No sockets and no clocks.
#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../support/check.hpp"
#include "arena_tool.h"
#include "cook.hpp"
#include "package.hpp"
#include "p2e/netconfig.h"
#include "p2e/netplay.h"
#include "project.hpp"

namespace fs = std::filesystem;

namespace {

enum { Winner = 7 };

struct Data {
    std::vector<Block> bytes;
    P2ePak pak{};
    std::vector<Block> arena() const { return std::vector<Block>((p2e_pak_world_memory(&pak) + 15) / 16); }
};

void load(Data& data)
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-netplay-" + p2e::idToString(p2e::newId()));
    fs::create_directories(dir);
    const p2e::Project project = p2e::createArenaProject(dir, "Foundry Circuit");
    const p2e::CookResult cooked = p2e::cook(project, p2e::loadScene(project));
    CHECK(cooked.blockers.empty() && cooked.warnings.empty());
    fs::remove_all(dir);
    data.bytes = aligned(cooked.pak);
    CHECK(p2e_pak_open(&data.pak, data.bytes.data(), cooked.pak.size()) == P2E_OK);
}

struct Random {
    std::uint64_t x;
    std::uint32_t next()
    {
        x ^= x >> 12, x ^= x << 25, x ^= x >> 27;
        return static_cast<std::uint32_t>((x * 2685821657736338717ull) >> 32);
    }
};

struct Datagram {
    std::uint32_t due;
    std::uint16_t port; // the client's, on either way
    std::vector<std::uint8_t> bytes;
};

const P2eUdpEndpoint kServer = {{192, 168, 1, 10}, 47800};
constexpr unsigned kLoss = 10, kDuplicate = 5, kDelay = 3, kJitter = 3; // percent, percent, ticks, ticks

struct Net;

// One console: its world, client and network facts.
struct Console {
    Net* net = nullptr;
    std::vector<Block> arena;
    P2eWorld world{};
    P2eNetArenaClient client{};
    std::unique_ptr<P2eNetPlay> play = std::make_unique<P2eNetPlay>();
    P2eNetPlayFacts facts = {P2E_NETPLAY_ADAPTER_READY, 1, P2E_NETPLAY_ADDRESS_READY};
    std::uint16_t port = 0;
    bool active = true, open = false, openFails = false;
    std::uint32_t opens = 0, sent = 0, sounds = 0;
    std::vector<Datagram> inbox;
    ArenaHunt hunt{};
    std::uint16_t extra = 0; // buttons held on top of the hunt's

    P2eNetPlayState state() const { return static_cast<P2eNetPlayState>(play->state); }
};

struct Net {
    const Data& data;
    Random random{0x6e6574706c6179ull};
    std::uint32_t frame = 0, lost = 0;
    bool impaired = false;
    std::vector<Datagram> up;
    Console consoles[2];
    // The server, when one runs.
    std::unique_ptr<P2eNetArenaServer> game;
    std::vector<Block> arena;
    P2eNetServer session{};
    bool started = false;
    unsigned players = 2;
    std::uint16_t nextPort = 40000;

    explicit Net(const Data& d) : data(d), arena(d.arena())
    {
        for (auto& c : consoles) {
            c.net = this;
            c.arena = d.arena();
            CHECK(p2e_netarena_client_init(&c.client, &c.world, &d.pak, c.arena.data(),
                                           c.arena.size() * sizeof(Block), p2e::kArenaGuestId, p2e_behaviours,
                                           p2e_behaviour_count) == P2E_OK);
            const P2eNetPlayHost host = {&c, open, close, send, receive};
            const P2eNetPlayGame playing = p2e_netarena_playing(&c.client, &c.world);
            p2e_netplay_init(c.play.get(), &playing, &host, 77u + static_cast<unsigned>(&c - consoles));
        }
    }
    std::uint64_t now() const { return frame * 1000ull / 60; }

    static int open(void* context)
    {
        Console& c = *static_cast<Console*>(context);
        if (c.openFails) return 0;
        c.port = c.net->nextPort++;
        c.open = true;
        c.inbox.clear();
        ++c.opens;
        return 1;
    }
    static void close(void* context)
    {
        Console& c = *static_cast<Console*>(context);
        c.open = false;
        c.inbox.clear();
    }
    void launch(std::vector<Datagram>& air, std::uint16_t port, const std::uint8_t* bytes, std::size_t length)
    {
        if (impaired && random.next() % 100 < kLoss) {
            lost++;
            return;
        }
        int copies = impaired && random.next() % 100 < kDuplicate ? 2 : 1;
        while (copies--)
            air.push_back({frame + (impaired ? kDelay + random.next() % (kJitter + 1) : 1u), port,
                           {bytes, bytes + length}});
    }
    static int send(void* context, const P2eUdpEndpoint* peer, const std::uint8_t* bytes, std::size_t length)
    {
        Console& c = *static_cast<Console*>(context);
        CHECK(c.open && peer->port == kServer.port);
        ++c.sent;
        if (c.facts.link_up) c.net->launch(c.net->up, c.port, bytes, length);
        return 1;
    }
    static int receive(void* context, P2eUdpEndpoint* peer, std::uint8_t* data, std::size_t* length)
    {
        Console& c = *static_cast<Console*>(context);
        CHECK(c.open);
        for (std::size_t i = 0; i < c.inbox.size(); i++) {
            if (c.inbox[i].due > c.net->frame) continue;
            *peer = kServer;
            *length = c.inbox[i].bytes.size();
            std::memcpy(data, c.inbox[i].bytes.data(), *length);
            c.inbox.erase(c.inbox.begin() + static_cast<std::ptrdiff_t>(i));
            return 1;
        }
        return 0;
    }

    /* The server: tools/netplay/arena_server.c without its socket. */
    static int reply(void* context, const P2eUdpEndpoint* peer, const std::uint8_t* bytes, std::size_t length)
    {
        Net& net = *static_cast<Net*>(context);
        for (auto& c : net.consoles)
            if (c.open && c.port == peer->port && c.facts.link_up) net.launch(c.inbox, c.port, bytes, length);
        return 1;
    }
    void start(std::uint64_t fingerprint = 0)
    {
        game = std::make_unique<P2eNetArenaServer>();
        const P2eNetArenaConfig config = {&data.pak, arena.data(), arena.size() * sizeof(Block),
                                          p2e::kArenaGuestId, p2e_behaviours, p2e_behaviour_count, players};
        CHECK(p2e_netarena_server_init(game.get(), &config) == P2E_OK);
        CHECK(p2e_net_server_init(&session, players,
                                  fingerprint ? fingerprint : p2e_netarena_fingerprint(&data.pak), 60, 15));
        started = false;
        up.clear();
    }
    void stop()
    {
        game.reset();
        up.clear();
    }
    void syncSlots()
    {
        for (unsigned i = 0; i < 2; i++)
            p2e_netarena_server_slot(game.get(), i, session.slots[i].established ? session.slots[i].session : 0);
    }
    void serve()
    {
        if (!game) return;
        std::vector<Datagram> waiting, due;
        for (auto& d : up) (d.due <= frame ? due : waiting).push_back(std::move(d));
        up = std::move(waiting);
        for (auto& d : due) {
            const P2eUdpEndpoint from = {{192, 168, 1, 20}, d.port};
            P2eNetInput in{};
            unsigned slot = 0;
            if (p2e_net_server_receive_input(&session, now(), game->tick, &from, d.bytes.data(), d.bytes.size(),
                                             reply, this, &slot, &in) == P2E_NET_DELIVERED) {
                syncSlots();
                p2e_netarena_server_input(game.get(), slot, &in, &session.slots[slot].input_ack);
            }
        }
        p2e_net_server_expire(&session, now());
        syncSlots();
        unsigned joined = 0;
        for (unsigned i = 0; i < 2; i++) joined += session.slots[i].established;
        if (!started) started = joined >= players;
        bool publish = false;
        if (started && !held) {
            CHECK(p2e_netarena_server_step(game.get()) == P2E_OK);
            publish = p2e_netarena_server_snapshot_due(game.get()) != 0;
        } else {
            publish = frame % P2E_NETGAME_SNAPSHOT_TICKS == 0;
        }
        if (publish) {
            static P2eNetWorldSnapshot shot;
            CHECK(p2e_netarena_server_snapshot(game.get(), &shot));
            for (unsigned i = 0; i < players; i++) {
                const std::uint32_t sequence = session.slots[i].next_sequence;
                if (p2e_net_server_send_world(&session, now(), i, &shot, reply, this) == P2E_NET_SENT)
                    p2e_netarena_server_sent(game.get(), i, sequence, shot.next_tick);
            }
        }
    }

    bool held = false, hunting = true;

    void tick()
    {
        ++frame;
        serve();
        for (auto& c : consoles) {
            if (!c.active) continue;
            p2e_netplay_frame(c.play.get(), now(), &c.facts);
            P2eNetInputSample sample{};
            if (hunting && c.client.link.have_snapshot && c.state() == P2E_NETPLAY_PLAYING && !held)
                sample = arena_hunt(&c.world, c.world.view_slot, &c.hunt);
            sample.buttons = static_cast<std::uint16_t>(sample.buttons | c.extra);
            p2e_netplay_tick(c.play.get(), now(), &sample);
            c.sounds += c.world.sound_count;
            c.world.sound_count = 0;
        }
    }
    void run(int ticks)
    {
        for (int i = 0; i < ticks; i++) tick();
    }
    // Until both conditions hold, or `ticks` pass.
    template <class Done> bool until(int ticks, Done done)
    {
        for (int i = 0; i < ticks && !done(); i++) tick();
        return done();
    }
    void configure(Console& c)
    {
        p2e_netplay_server(c.play.get(), &kServer);
    }
    // Hold the server's state on offer until the clients have it, then compare.
    void agree()
    {
        held = true;
        const bool was = impaired;
        impaired = false;
        run(120);
        impaired = was;
        held = false;
        const P2eNetArenaServer& g = *game;
        for (auto& k : consoles) {
            if (!k.active) continue;
            p2e_netarena_client_authority(&k.client, &k.world);
            CHECK(k.client.link.next_tick == g.tick && !k.client.link.mismatched);
            for (unsigned i = 0; i < P2E_NET_WORLD_VARS; i++) CHECK(k.client.game.var[i] == g.game.var[i]);
            const std::uint32_t entity[2] = {p2e_player(&g.world), g.guest};
            for (unsigned a = 0; a < 2; a++)
                for (unsigned axis = 0; axis < 3; axis++)
                    CHECK(p2e_netarena_fine(k.world.entities[entity[a]].position[axis]) ==
                          p2e_netarena_fine(g.world.entities[entity[a]].position[axis]));
            CHECK(arena_entity_hash(&k.world, k.client.replicated, nullptr) ==
                  arena_entity_hash(&g.world, g.replicated, nullptr));
        }
    }
};

} // namespace

namespace {

bool says(const P2eNetPlay* play, const char* text, const char* detail = nullptr)
{
    char lines[P2E_NETPLAY_LINES][P2E_NETPLAY_LINE];
    const unsigned n = p2e_netplay_message(play, detail, lines);
    for (unsigned i = 0; i < n; i++)
        if (std::strstr(lines[i], text)) return true;
    return false;
}

void states(const Data& data)
{
    auto net = std::make_unique<Net>(data);
    Console& c = net->consoles[0];
    P2eNetPlay* play = c.play.get();
    net->consoles[1].active = false;

    // No usable settings: said, with the parser's words, and read again.
    p2e_netplay_server(play, nullptr);
    net->run(2);
    CHECK(c.state() == P2E_NETPLAY_BAD_CONFIG && !c.opens);
    CHECK(says(play, "NETWORK.CFG") && says(play, "no server= line", "no server= line") && says(play, "START"));
    CHECK(p2e_netplay_retry(play) == P2E_NETPLAY_READ_CONFIG);
    net->configure(c);

    // The adapter starting, or absent, which nothing but a restart mends.
    c.facts = {P2E_NETPLAY_ADAPTER_STARTING, 0, P2E_NETPLAY_ADDRESS_PENDING};
    net->run(2);
    CHECK(c.state() == P2E_NETPLAY_STARTING && says(play, "STARTING"));
    c.facts.adapter = P2E_NETPLAY_ADAPTER_FAILED;
    net->run(2);
    CHECK(c.state() == P2E_NETPLAY_NO_ADAPTER && says(play, "NO NETWORK ADAPTER") && !says(play, "START TO"));
    CHECK(!p2e_netplay_retryable(c.state()) && !p2e_netplay_retry(play));

    // No link, then no address, then one.
    c.facts.adapter = P2E_NETPLAY_ADAPTER_READY;
    net->run(60);
    CHECK(c.state() == P2E_NETPLAY_NO_LINK && says(play, "CABLE") && !c.opens);
    c.facts.link_up = 1;
    net->run(14 * 60);
    CHECK(c.state() == P2E_NETPLAY_ADDRESS && says(play, "ADDRESS") && !c.opens);
    net->run(2 * 60);
    CHECK(c.state() == P2E_NETPLAY_NO_ADDRESS && says(play, "DHCP"));
    CHECK(p2e_netplay_retry(play) == P2E_NETPLAY_RESTART_ADDRESS);
    net->run(2);
    CHECK(c.state() == P2E_NETPLAY_ADDRESS); // the wait starts again
    c.facts.address = P2E_NETPLAY_ADDRESS_FAILED;
    net->run(2);
    CHECK(c.state() == P2E_NETPLAY_NO_ADDRESS);

    // An address and nobody there.
    c.facts.address = P2E_NETPLAY_ADDRESS_READY;
    net->run(2);
    CHECK(c.state() == P2E_NETPLAY_CONNECTING && c.opens == 1 && says(play, "192.168.1.10 PORT 47800"));
    net->run(6 * 60);
    CHECK(c.state() == P2E_NETPLAY_NO_SERVER && says(play, "NO ANSWER") && c.sent == 5);
    net->run(60);
    CHECK(c.sent == 5 && !p2e_netplay_retry(play) && !c.open);
    net->run(2);
    CHECK(c.state() == P2E_NETPLAY_CONNECTING && c.opens == 2);

    // A socket that will not open is the same as no answer.
    c.openFails = true;
    net->run(6 * 60);
    CHECK(c.state() == P2E_NETPLAY_NO_SERVER);
    p2e_netplay_retry(play);
    net->run(2);
    CHECK(c.state() == P2E_NETPLAY_NO_SERVER);
    c.openFails = false;

    // Other game data.
    net->start(p2e_netarena_fingerprint(&data.pak) ^ 1u);
    p2e_netplay_retry(play);
    net->run(10);
    CHECK(c.state() == P2E_NETPLAY_REJECTED_CONTENT && says(play, "OTHER GAME DATA") && says(play, "START"));

    // A server with no place left: one player only, and it is taken.
    net->players = 1;
    net->start();
    net->consoles[1].active = true;
    net->configure(net->consoles[1]);
    net->run(30);
    CHECK(net->consoles[1].state() == P2E_NETPLAY_PLAYING);
    p2e_netplay_retry(play);
    net->run(10);
    CHECK(c.state() == P2E_NETPLAY_REJECTED_FULL && says(play, "FULL"));

    // Alone on a two-player server: waiting, for longer than the server keeps
    // a silent client.
    net->players = 2;
    net->start();
    net->consoles[1].active = false;
    p2e_netplay_retry(play);
    net->run(40 * 60);
    CHECK(c.state() == P2E_NETPLAY_WAITING && says(play, "WAITING FOR THE OTHER"));
    CHECK(net->session.slots[0].established && !net->started && !c.client.link.have_snapshot);
    CHECK(!p2e_netplay_retryable(c.state()));

    // It stops: said after the quiet time, and not before.
    net->stop();
    net->run(2 * 60);
    CHECK(c.state() == P2E_NETPLAY_WAITING);
    net->run(2 * 60);
    CHECK(c.state() == P2E_NETPLAY_SERVER_GONE && says(play, "STOPPED ANSWERING") && says(play, "START"));
    net->run(20 * 60); // the session has expired, and the message stays
    CHECK(c.state() == P2E_NETPLAY_SERVER_GONE && c.play->session.phase == P2E_NET_EXPIRED);

    // A scene change stops the client; a new attempt starts clean.
    net->start();
    p2e_netplay_retry(play);
    net->run(30);
    CHECK(c.state() == P2E_NETPLAY_WAITING);
    c.client.link.status = P2E_NETGAME_SCENE_CHANGED;
    net->run(2);
    CHECK(c.state() == P2E_NETPLAY_SCENE_CHANGED && says(play, "CHANGED SCENE"));
    p2e_netplay_retry(play);
    CHECK(c.client.link.status == P2E_NETGAME_RUNNING && c.client.link.scene_id && c.client.link.pak == &data.pak);

    CHECK(std::string(p2e_netplay_name(P2E_NETPLAY_PLAYING)) == "playing");
    CHECK(std::string(p2e_netplay_name(P2E_NETPLAY_STATES)) == "unknown");
}

void match(const Data& data)
{
    auto net = std::make_unique<Net>(data);
    Console &one = net->consoles[0], &two = net->consoles[1];
    net->impaired = true;
    net->start();
    for (auto& c : net->consoles) net->configure(c);
    // Buttons the protocol does not carry are cleared, not refused.
    one.extra = 0x0306; // L2, R2, L3, R3
    CHECK(net->until(600, [&] { return one.state() == P2E_NETPLAY_PLAYING && two.state() == P2E_NETPLAY_PLAYING; }));
    CHECK(one.play->session.player_slot != two.play->session.player_slot);

    CHECK(net->until(60 * 60 * 8, [&] { return net->game->game.var[Winner] != 0; }));
    const int winner = net->game->game.var[Winner];
    net->run(90);
    net->agree();
    CHECK(one.state() == P2E_NETPLAY_PLAYING && two.state() == P2E_NETPLAY_PLAYING);
    CHECK(net->game->slots[0].count.accepted > 0 && net->game->slots[1].count.accepted > 0);
    for (auto& c : net->consoles) {
        CHECK(c.client.game.var[Winner] == winner && c.sounds > 0 && c.opens == 1);
        CHECK(!says(c.play.get(), "")); // nothing to say while playing
    }
    std::printf("match: winner %d after %lu ticks, %lu datagrams lost, %lu and %lu ignored\n", winner,
                static_cast<unsigned long>(net->game->tick), static_cast<unsigned long>(net->lost),
                static_cast<unsigned long>(one.play->dropped), static_cast<unsigned long>(two.play->dropped));

    // A short loss of the link: said, and the match goes on without a retry.
    one.facts.link_up = 0;
    net->run(60);
    CHECK(one.state() == P2E_NETPLAY_NO_LINK && two.state() == P2E_NETPLAY_PLAYING);
    one.facts.link_up = 1;
    net->run(30);
    CHECK(one.state() == P2E_NETPLAY_PLAYING && one.opens == 1);
    net->agree();

    // A long one: both sides give the session up; the pad brings it back.
    one.facts.link_up = 0;
    net->run(20 * 60);
    CHECK(one.state() == P2E_NETPLAY_NO_LINK);
    one.facts.link_up = 1;
    net->run(30);
    CHECK(one.state() == P2E_NETPLAY_SERVER_GONE);
    p2e_netplay_retry(one.play.get());
    CHECK(net->until(600, [&] { return one.state() == P2E_NETPLAY_PLAYING; }));
    CHECK(one.opens == 2);
    net->agree();

    // The server stops mid-match and another starts.
    net->stop();
    net->run(4 * 60);
    CHECK(one.state() == P2E_NETPLAY_SERVER_GONE && two.state() == P2E_NETPLAY_SERVER_GONE);
    net->start();
    for (auto& c : net->consoles) p2e_netplay_retry(c.play.get());
    CHECK(net->until(600, [&] { return one.state() == P2E_NETPLAY_PLAYING && two.state() == P2E_NETPLAY_PLAYING; }));
    CHECK(net->game->tick < 600 && !net->game->game.var[Winner]);
    net->run(120);
    net->agree();
}

// The settings file an export writes: everything but the server's address.
void settingsTemplate()
{
    std::string text = p2e::networkTemplate();
    P2eNetConfig config{};
    char error[P2E_NETCONFIG_ERROR] = "";
    CHECK(!p2e_netconfig_parse(&config, text.data(), text.size(), error));
    CHECK(std::strstr(error, "set server to the server's address"));
    const std::size_t at = text.find("server=\r\n");
    CHECK(at != std::string::npos);
    text.insert(at + 7, "192.168.1.10");
    CHECK(p2e_netconfig_parse(&config, text.data(), text.size(), error));
    CHECK(config.dhcp && config.server.port == P2E_NETCONFIG_PORT);
}

} // namespace

int main()
{
    settingsTemplate();
    Data data;
    load(data);
    states(data);
    match(data);
    return checkResult();
}
