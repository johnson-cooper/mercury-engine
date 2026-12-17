// The co-op role-playing game (contract C24): two scripted players finish it
// against the server over an impaired in-process link, under both rule sets,
// with what each is shown compared with the server along the way, a player lost
// and back in a conversation, in the village and in a fight, and both lost at
// once. No sockets and no clocks.
#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../support/check.hpp"
#include "cook.hpp"
#include "p2e/netplay.h"
#include "project.hpp"
#include "rpg_bot.h"
#include "rpg_tool.h"

namespace fs = std::filesystem;

namespace {

struct Data {
    std::vector<Block> bytes;
    P2ePak pak{};
    std::vector<Block> arena() const { return std::vector<Block>((p2e_pak_world_memory(&pak) + 15) / 16); }
};

void load(Data& data)
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-netparty-" + p2e::idToString(p2e::newId()));
    fs::create_directories(dir);
    const p2e::Project project = p2e::createRpgProject(dir, "The Quiet Bell");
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
constexpr unsigned kLoadFrames = 60, kChangeLoss = 60, kChangeFrames = 120;
constexpr unsigned kSeats = P2E_NET_PARTY_PLAYERS;

struct Net;

// One console: its world, client and facts. A new client is all of these anew.
struct Client {
    std::vector<Block> arena;
    P2eWorld world{};
    P2eNetPartyClient party{};
    P2eNetPlay play{};
    RpgBot bot{};
};

struct Console {
    Net* net = nullptr;
    unsigned index = 0;
    std::unique_ptr<Client> own;
    P2eNetPlayFacts facts = {P2E_NETPLAY_ADAPTER_READY, 1, P2E_NETPLAY_ADDRESS_READY};
    std::uint16_t port = 0;
    bool open = false;
    unsigned loading = 0, retries = 0, loads = 0;
    std::uint32_t sounds = 0;
    std::vector<Datagram> inbox;

    P2eNetPlayState state() const { return static_cast<P2eNetPlayState>(own->play.state); }
    unsigned seat() const { return own->party.slot; }
};

struct Net {
    const Data& data;
    int rules;
    Random random{0x7061727479ull};
    std::uint32_t frame = 0, lost = 0, stormUntil = 0, pending = P2E_NONE;
    bool impaired = true, held = false, started = false;
    std::vector<Datagram> up;
    Console consoles[kSeats];
    std::unique_ptr<P2eNetPartyServer> game = std::make_unique<P2eNetPartyServer>();
    std::vector<Block> arena;
    P2eNetServer session{};
    std::uint16_t nextPort = 40000;
    // Per seat of datagrams on the way, over ticks played.
    std::uint64_t down = 0, upward = 0, playing = 0;
    std::size_t largest = 0;
    unsigned agreements = 0;

    Net(const Data& d, int r) : data(d), rules(r), arena(d.arena())
    {
        const P2eNetPartyConfig config = {&data.pak, arena.data(), arena.size() * sizeof(Block),
                                          P2E_NETPARTY_TEMPLATE_GUEST, p2e_behaviours, p2e_behaviour_count};
        CHECK(p2e_netparty_server_init(game.get(), &config) == P2E_OK);
        CHECK(!game->unbound_scripts);
        CHECK(p2e_net_server_init(&session, kSeats, p2e_netparty_fingerprint(&data.pak), 60, 15));
        session.idle_ms = P2E_NETPARTY_IDLE_MS;
        for (unsigned i = 0; i < kSeats; i++) {
            consoles[i].net = this;
            consoles[i].index = i;
            boot(consoles[i]);
        }
    }
    std::uint64_t now() const { return frame * 1000ull / 60; }

    void boot(Console& c)
    {
        c.own = std::make_unique<Client>();
        c.loading = 0;
        c.own->arena = data.arena();
        CHECK(p2e_netparty_client_init(&c.own->party, &c.own->world, &data.pak, c.own->arena.data(),
                                       c.own->arena.size() * sizeof(Block), P2E_NETPARTY_TEMPLATE_GUEST,
                                       p2e_behaviours, p2e_behaviour_count) == P2E_OK);
        const P2eNetPlayHost host = {&c, open, close, send, receive};
        const P2eNetPlayGame game_ = p2e_netparty_playing(&c.own->party, &c.own->world);
        p2e_netplay_init(&c.own->play, &game_, &host, 901u + c.index + 16u * c.retries++);
        p2e_netplay_server(&c.own->play, &kServer);
        rpg_bot_init(&c.own->bot, rules);
    }

    static int open(void* context)
    {
        Console& c = *static_cast<Console*>(context);
        c.port = c.net->nextPort++;
        c.open = true;
        c.inbox.clear();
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
        const unsigned loss = frame < stormUntil ? kChangeLoss : kLoss;
        largest = std::max(largest, length);
        if (impaired && random.next() % 100 < loss) {
            lost++;
            return;
        }
        int copies = impaired && random.next() % 100 < kDuplicate ? 2 : 1;
        while (copies--) // the jitter reorders
            air.push_back({frame + (impaired ? kDelay + random.next() % (kJitter + 1) : 1u), port,
                           {bytes, bytes + length}});
    }
    static int send(void* context, const P2eUdpEndpoint* peer, const std::uint8_t* bytes, std::size_t length)
    {
        Console& c = *static_cast<Console*>(context);
        CHECK(c.open && peer->port == kServer.port);
        if (c.net->started && !c.net->held) c.net->upward += length;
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

    /* The server: tools/netplay/rpg_server.c without its socket. */
    static int reply(void* context, const P2eUdpEndpoint* peer, const std::uint8_t* bytes, std::size_t length)
    {
        Net& net = *static_cast<Net*>(context);
        if (net.started && !net.held) net.down += length;
        for (auto& c : net.consoles)
            if (c.open && c.port == peer->port && c.facts.link_up) net.launch(c.inbox, c.port, bytes, length);
        return 1;
    }
    void syncSlots()
    {
        for (unsigned i = 0; i < kSeats; i++)
            p2e_netparty_server_slot(game.get(), i, session.slots[i].established ? session.slots[i].session : 0);
    }
    void serve()
    {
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
                p2e_netparty_server_input(game.get(), slot, &in);
            }
        }
        p2e_net_server_expire(&session, now());
        syncSlots();
        unsigned joined = 0;
        for (unsigned i = 0; i < kSeats; i++) joined += session.slots[i].established;
        if (!started) started = joined == kSeats;
        bool publish = frame % P2E_NETGAME_SNAPSHOT_TICKS == 0;
        if (started && !held) {
            const std::uint32_t tick = game->tick;
            CHECK(p2e_netparty_server_step(game.get()) == P2E_OK);
            if (game->tick != tick) publish = p2e_netparty_server_snapshot_due(game.get()) != 0;
            /* Any tick can be the one a snapshot shows: never an empty talk box. */
            const std::uint32_t box = p2e_find(&game->world, p2e_hash("talk-ui"), P2E_NONE);
            CHECK(game->world.dialogue || box == P2E_NONE || !p2e_enabled(&game->world, box));
        }
        /* A change of scene meets a bad link. */
        if (game->world.pending_scene != P2E_NONE && game->world.pending_scene != pending)
            stormUntil = frame + kChangeFrames;
        pending = game->world.pending_scene;
        if (publish) {
            static P2eNetParty shot;
            CHECK(p2e_netparty_server_snapshot(game.get(), &shot));
            for (unsigned i = 0; i < kSeats; i++) p2e_net_server_send_party(&session, now(), i, &shot, reply, this);
        }
    }

    void tick()
    {
        ++frame;
        serve();
        if (started && !held) ++playing;
        for (auto& c : consoles) {
            Client& k = *c.own;
            if (c.loading) { // as a console that reads its disc: nothing else happens
                if (--c.loading) continue;
                CHECK(p2e_world_init(&k.world, &data.pak, k.party.want_scene, k.arena.data(),
                                     k.arena.size() * sizeof(Block)) == P2E_OK);
                p2e_netparty_client_entered(&k.party, &k.world);
                ++c.loads;
            }
            p2e_netplay_frame(&k.play, now(), &c.facts);
            if (k.party.want_scene != P2E_NONE) {
                c.loading = kLoadFrames;
                continue;
            }
            P2eNetInputSample sample{};
            if (!held && c.state() == P2E_NETPLAY_PLAYING) sample = rpg_bot(&k.bot, &k.world);
            p2e_netplay_tick(&k.play, now(), &sample);
            c.sounds += k.world.sound_count;
            k.world.sound_count = 0;
        }
    }
    void run(int frames)
    {
        for (int i = 0; i < frames; i++) tick();
    }
    int var(unsigned i) const { return game->game.var[i]; }

    // Hold the server still until the clients have its state, then compare.
    void agree(const char* when)
    {
        const bool was = impaired;
        held = true;
        impaired = false;
        run(240);
        const P2eNetPartyServer& g = *game;
        unsigned compared = 0;
        for (auto& c : consoles) {
            Client& k = *c.own;
            if (c.state() != P2E_NETPLAY_PLAYING || !c.facts.link_up || !g.slots[c.seat()].session) continue;
            p2e_netparty_client_authority(&k.party, &k.world);
            const bool same =
                k.party.link.next_tick == g.tick && !k.party.link.mismatched &&
                k.party.link.scene_id == data.pak.entries[g.world.scene_entry].asset_id &&
                k.world.scene_entry == g.world.scene_entry &&
                std::equal(g.game.var, g.game.var + P2E_NET_PARTY_VARS, k.party.game.var) &&
                !std::memcmp(k.party.game.inventory, g.game.inventory, sizeof g.game.inventory) &&
                !std::memcmp(k.party.game.stages, g.game.stages, sizeof g.game.stages) &&
                !std::memcmp(k.party.game.equipped, g.game.equipped, sizeof g.game.equipped) &&
                k.world.dialogue == g.world.dialogue &&
                (!g.world.dialogue || k.world.dialogue_node == g.world.dialogue_node) &&
                rpg_entity_hash(&k.world, nullptr) == rpg_entity_hash(&g.world, nullptr);
            if (!same) {
                std::fprintf(stderr, "disagreement %s, seat %u\nserver:\n", when, c.seat() + 1);
                rpg_write_state(stderr, g.tick, &g.world, &g.game);
                std::fprintf(stderr, "client:\n");
                rpg_write_state(stderr, k.party.link.next_tick, &k.world, &k.party.game);
            }
            CHECK(same);
            ++compared;
        }
        CHECK(compared);
        ++agreements;
        held = false;
        impaired = was;
    }
};

// A player lost and back.
struct Drop {
    const char* where;
    bool fresh, both; // a new client takes the seat; or both are lost
    int state = 0;
    unsigned seat = 0, since = 0, tick = 0, rejoins = 0;
};

bool here(const Drop& d, const Net& net)
{
    const P2eNetPartyServer& g = *net.game;
    const int mode = net.var(RPG_V_MODE), place = net.var(RPG_V_PLACE);
    const std::string where = d.where;
    if (!net.started) return false;
    if (where == "dialogue") return g.world.dialogue && mode == RPG_TALK;
    if (where == "village") return place == RPG_TOWN && mode == RPG_WALK && net.var(RPG_V_CHESTS) & 1;
    if (where == "fight")
        return place == RPG_VAULT && net.var(RPG_V_FOE) && (net.rules == RPG_REAL || mode == RPG_COMMAND);
    return place == RPG_VAULT && mode == RPG_WALK && net.var(RPG_V_BEATEN) != 0; // both
}

Console* seated(Net& net, unsigned seat)
{
    for (auto& c : net.consoles)
        if (c.seat() == seat) return &c;
    return nullptr;
}

// One step of the drop. Returns false once it is over.
bool lose(Drop& d, Net& net)
{
    P2eNetPartyServer& g = *net.game;
    if (d.state == 0) {
        if (!here(d, net)) return true;
        // Who leads is who matters in a talk or a turn.
        d.seat = std::string(d.where) == "village" ? 1u : static_cast<unsigned>(net.var(P2E_PARTY_LEAD_VAR)) & 1u;
        for (auto& c : net.consoles)
            if (d.both || c.seat() == d.seat) c.facts.link_up = 0;
        d.since = net.frame;
        d.rejoins = g.rejoins;
        d.state = 1;
    } else if (d.state == 1) {
        // The seat is free after the server's idle time.
        if (g.slots[d.seat].session || (d.both && g.slots[d.seat ^ 1u].session)) {
            CHECK(net.frame - d.since < 60 * 7);
            return true;
        }
        d.since = net.frame;
        d.tick = g.tick;
        d.state = 2;
    } else if (d.state == 2) {
        if (net.frame - d.since < 300) return true;
        if (d.both) {
            CHECK(g.tick == d.tick); // nobody to play it: it waits
        } else {
            CHECK(g.tick > d.tick); // the other plays on
            CHECK(!p2e_enabled(&g.world, d.seat ? g.guest : p2e_player(&g.world)));
            CHECK((static_cast<unsigned>(net.var(P2E_PARTY_LEAD_VAR)) & 1u) != d.seat ||
                  (net.var(RPG_V_MODE) != RPG_TALK && net.var(RPG_V_MODE) != RPG_COMMAND));
            net.agree((std::string("alone, after ") + d.where).c_str());
        }
        for (auto& c : net.consoles) {
            if (!d.both && c.seat() != d.seat) continue;
            c.facts.link_up = 1;
            if (d.fresh) net.boot(c);
        }
        d.since = net.frame;
        d.state = 3;
    } else {
        bool back = true;
        for (auto& c : net.consoles) {
            if (c.state() == P2E_NETPLAY_PLAYING && c.facts.link_up && g.slots[c.seat()].session) continue;
            back = false;
            // As the player would: START, once told the server is lost or full.
            if (p2e_netplay_retryable(c.state()) && c.state() != P2E_NETPLAY_NO_LINK) p2e_netplay_retry(&c.own->play);
        }
        CHECK(net.frame - d.since < 60 * 30);
        if (!back) return true;
        CHECK(g.slots[0].session && g.slots[1].session && seated(net, 0) && seated(net, 1));
        CHECK(!g.bound || g.rejoins > d.rejoins);
        net.agree((std::string("back, after ") + d.where).c_str());
        std::printf("  lost and back in the %s: seat %u at tick %u%s%s\n", d.where, d.seat + 1, g.tick,
                    d.fresh ? ", a new client" : "", d.both ? ", both" : "");
        return false;
    }
    return true;
}

// The wounds rules, which the scripted players are too good to meet: health is
// taken from the server's state, and the game does the rest.
void wound(int& step, Net& net)
{
    P2eNetPartyServer& g = *net.game;
    const int place = net.var(RPG_V_PLACE), mode = net.var(RPG_V_MODE);
    int32_t* health[2] = {&g.game.var[RPG_V_HP], &g.game.var[RPG_V_HP2]};
    const auto shown = [&](const char* tag) {
        const std::uint32_t e = p2e_find(&g.world, p2e_hash(tag), P2E_NONE);
        return e != P2E_NONE && p2e_enabled(&g.world, e);
    };
    if (step == 0 && place == RPG_VAULT && mode == RPG_WALK) {
        *health[1] = 0;
        step = 1;
    } else if (step == 1) {
        net.run(30);
        CHECK(shown("down-2") && !shown("down-1"));
        net.agree("with one down");
        step = 2;
    } else if (step == 2 && *health[1] > 0) {
        CHECK(*health[1] == 10); // helped up by the other
        net.run(2);
        CHECK(!shown("down-2"));
        net.agree("helped up");
        step = 3;
    } else if (step == 3 && place == RPG_VAULT && mode == RPG_WALK && net.var(RPG_V_BEATEN)) {
        *health[0] = *health[1] = 0;
        step = 4;
    } else if (step == 4 && place == RPG_TOWN) {
        CHECK(*health[0] == 30 && *health[1] == 30 && net.var(RPG_V_FALLS) == 1);
        net.agree("after the fall");
        std::printf("  one down and helped up; both down and back in the village\n");
        step = 5;
    }
}

void play(const Data& data, int rules, std::vector<Drop> drops, bool wounds = false)
{
    auto net = std::make_unique<Net>(data, rules);
    std::array<int, 4> last{};
    std::size_t drop = 0;
    bool ended = false;
    int wounded = 0;
    unsigned turns = 0; // who has had one, a bit each
    for (int i = 0; i < 90000 && !ended; i++) {
        net->tick();
        if (drop < drops.size() && !lose(drops[drop], *net)) drop++;
        if (wounds) wound(wounded, *net);
        if (net->var(RPG_V_MODE) == RPG_COMMAND) turns |= 1u << (net->var(P2E_PARTY_LEAD_VAR) & 1);
        const std::array<int, 4> now = {net->var(RPG_V_PLACE), net->game->game.stages[0], net->var(RPG_V_CHESTS),
                                        net->var(RPG_V_BEATEN)};
        // A checkpoint whenever the party gets somewhere and all are playing.
        if (now != last && net->started && (drop >= drops.size() || !drops[drop].state) &&
            now[0] != RPG_TITLE && net->consoles[0].state() == P2E_NETPLAY_PLAYING &&
            net->consoles[1].state() == P2E_NETPLAY_PLAYING) {
            last = now;
            net->agree("at a checkpoint");
        }
        ended = net->var(RPG_V_PLACE) == RPG_ENDING && net->consoles[0].own->bot.ended > 60 &&
                net->consoles[1].own->bot.ended > 60;
    }
    const P2eNetPartyServer& g = *net->game;
    if (!ended) rpg_write_state(stderr, g.tick, &g.world, &g.game);
    CHECK(ended);
    CHECK(drop == drops.size());
    CHECK(!wounds || wounded == 5);
    CHECK(rules != RPG_TURNS || turns == 3);
    CHECK(g.game.stages[0] == 255 && net->var(RPG_V_BEATEN) == 31 && net->var(RPG_V_CHESTS) == 3);
    CHECK(!g.omitted_moved);
    net->agree("at the end");
    for (auto& c : net->consoles) CHECK(c.sounds > 0 && c.loads > 0);
    const double seconds = static_cast<double>(net->playing) / 60.0;
    CHECK(net->largest <= P2E_NET_MAX_BYTES);
    std::printf("%s: ended at tick %u, %u scene changes, %u falls, %u rejoins, %u agreements, %u datagrams lost\n"
                "  per client: %.0f bytes/s down, %.0f bytes/s up (UDP payload); largest datagram %zu, "
                "moved at most %u\n",
                rules == RPG_REAL ? "real time" : "turns", g.tick, g.scene_changes,
                static_cast<unsigned>(net->var(RPG_V_FALLS)), g.rejoins, net->agreements, net->lost,
                static_cast<double>(net->down) / kSeats / seconds,
                static_cast<double>(net->upward) / kSeats / seconds, net->largest, g.most_moved);
}

// What the cooked game must satisfy, and what is refused.
void refusals(const Data& data)
{
    static_assert(p2e::kRpgPartnerId == P2E_NETPARTY_TEMPLATE_GUEST, "the template and the protocol name one body");
    CHECK(p2e_netparty_check(&data.pak, P2E_NETPARTY_TEMPLATE_GUEST) == P2E_OK);
    CHECK(p2e_netparty_check(&data.pak, P2E_NETPARTY_TEMPLATE_GUEST + 1) == P2E_ERR_FORMAT);
    CHECK(p2e_netparty_fingerprint(&data.pak) != p2e_netgame_fingerprint(&data.pak));

    auto net = std::make_unique<Net>(data, RPG_REAL);
    // With nobody seated nothing happens.
    CHECK(p2e_netparty_server_step(net->game.get()) == P2E_OK && !net->game->tick);
    net->impaired = false;
    net->run(120);
    CHECK(net->started && net->game->tick);
    P2eNetParty snapshot;
    CHECK(p2e_netparty_server_snapshot(net->game.get(), &snapshot));
    Client& k = *net->consoles[0].own;
    const std::uint32_t taken = k.party.link.accepted;
    ++snapshot.next_tick;
    P2eNetParty wrong = snapshot;
    ++wrong.entity_count;
    CHECK(!p2e_netparty_client_snapshot(&k.party, &k.world, &wrong, nullptr));
    wrong = snapshot;
    ++wrong.item_count;
    CHECK(!p2e_netparty_client_snapshot(&k.party, &k.world, &wrong, nullptr));
    wrong = snapshot;
    wrong.scene_id ^= 1;
    CHECK(!p2e_netparty_client_snapshot(&k.party, &k.world, &wrong, nullptr));
    wrong = snapshot;
    wrong.dialogue = 200;
    CHECK(!p2e_netparty_client_snapshot(&k.party, &k.world, &wrong, nullptr));
    wrong = snapshot;
    wrong.sound_count = 1;
    wrong.sounds[0] = 60000;
    CHECK(!p2e_netparty_client_snapshot(&k.party, &k.world, &wrong, nullptr));
    CHECK(k.party.link.accepted == taken && k.party.link.mismatched == 5);
    CHECK(p2e_netparty_client_snapshot(&k.party, &k.world, &snapshot, nullptr));
    CHECK(!p2e_netparty_client_snapshot(&k.party, &k.world, &snapshot, nullptr)); // not newer
}

} // namespace

int main()
{
    Data data;
    load(data);
    refusals(data);
    play(data, RPG_REAL, {{"dialogue", false, false}, {"village", false, false}, {"fight", true, false}});
    play(data, RPG_TURNS,
         {{"dialogue", true, false}, {"village", false, false}, {"fight", false, false}, {"vault", false, true}});
    play(data, RPG_REAL, {}, true);
    return checkResult();
}
