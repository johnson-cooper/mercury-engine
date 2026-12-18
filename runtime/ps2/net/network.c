// The settings beside GAME.PAK, the Ethernet adapter, the address, and what is
// said on screen, around p2e/netplay.h. Every IOP request is made here on the
// main thread (D-029): the modules, one file read and netman's binding. After
// that nothing waits: sockets are nonblocking and the link state is a variable
// the IOP updates.
#include "network.h"

#if P2E_FEATURE_NETWORK
#include "../ee/audio.h"
#include "../ee/boot.h"
#include "../ee/renderer.h"
#include "../ee/sectors.h"
#include "p2e/game.h"
#include "p2e/netconfig.h"
#include "p2e/udp.h"

#include <delaythread.h>
#include <fcntl.h>
#include <kernel.h>
#include <loadfile.h>
#include <netman.h>
#include <netman_rpc.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcomment" /* PS2Build v2026.11.11 ps2ip.h comment */
#include <ps2ip.h>
#pragma GCC diagnostic pop
#include <sbv_patches.h>
#include <sifrpc.h>
#include <stdio.h>
#include <string.h>
#include <timer.h>
#include <unistd.h>
#include "dev9_irx.h"
#include "netman_irx.h"
#include "smap_irx.h"

enum {
    BIND_US = 5000, BIND_SECONDS = 2,
    FIRST_PORT = 49152, PORTS = 16384,
    LINK_SECONDS = 6, // a link takes a few to come up: still starting until then
    DHCP_POLL_FRAMES = 6, REPORT_FRAMES = 600,
    PATH_BYTES = 256
};

// Which game this is: a build for the race (P2E_NET_RACE) is the race's client, whose
// startup scene is a networked race; else the startup scene decides, the first-person
// arena or the two-player party game.
static struct {
#if P2E_NET_RACE
    P2eNetRaceClient race;
#elif P2E_FEATURE_3D
    P2eNetArenaClient client;
    u64 replay_started;
#endif
#if !P2E_NET_RACE
    P2eNetPartyClient party;
#endif
    P2eWorld *world;
#if !P2E_NET_RACE
    uint8_t arena_game;
#endif
    P2eNetPlay play;
    P2eNetConfig config;
    char config_error[P2E_NETCONFIG_ERROR];
    const P2ePak *pak;
    void *arena;
    size_t arena_size;
#if !P2E_NET_RACE
    uint64_t actor; // the second player's entity
#endif
    P2eUdpSocket socket;
    uint8_t adapter; // P2eNetPlayAdapter
    uint8_t config_ok, config_wanted, shown, linked, dhcp_asked, dhcp_bound, dhcp_failed, dhcp_off;
    u64 started; // when the adapter did
    char lease[16]; // the address DHCP gave, until it is printed
    unsigned frames, opens, buttons;
    int said, said_match; // the state last printed, and the match's
} net;

/* --- The socket the client asks for ---------------------------------------- */

static void close_socket(void *context)
{
    (void)context;
    p2e_udp_close(&net.socket);
}

static int open_socket(void *context)
{
    const u64 ticks = GetTimerSystemTime();
    close_socket(context);
    // The clock at the moment of connecting, so that no two runs or attempts
    // offer the same nonce; netplay reads the seed after this returns.
    net.play.seed ^= ticks;
    const P2eUdpEndpoint local = {{0, 0, 0, 0}, (uint16_t)(FIRST_PORT + (ticks + ++net.opens * 7919u) % PORTS)};
    return p2e_udp_open(&net.socket, &local) == P2E_UDP_OK;
}

static int send_datagram(void *context, const P2eUdpEndpoint *peer, const uint8_t *data, size_t length)
{
    (void)context;
    return p2e_udp_send(&net.socket, peer, data, length) == P2E_UDP_OK;
}

static int receive_datagram(void *context, P2eUdpEndpoint *peer, uint8_t *data, size_t *length)
{
    (void)context;
    switch (p2e_udp_receive(&net.socket, peer, data, P2E_NET_MAX_BYTES, length)) {
    case P2E_UDP_OK: return 1;
    case P2E_UDP_TOO_LARGE:
    case P2E_UDP_SHORT_BUFFER:
    case P2E_UDP_INVALID: return net.socket.open ? -1 : 0;
    default: return 0;
    }
}

/* --- The settings ----------------------------------------------------------- */

static void read_config(void)
{
    static char text[P2E_NETCONFIG_BYTES + 1]; // one byte more shows an over-long file
    char path[PATH_BYTES];
    int length = 0, bytes = 0, fd = -1;
    net.config_ok = 0;
    audio_lock(1);
    if (boot_sibling(P2E_NETCONFIG_FILE, path, sizeof path)) fd = open(path, O_RDONLY);
    if (fd >= 0) {
        do {
            bytes = read(fd, text + length, sizeof text - length);
            if (bytes > 0) length += bytes;
        } while (bytes > 0 && length < (int)sizeof text);
        close(fd);
    }
    audio_lock(0);
    if (fd < 0)
        snprintf(net.config_error, sizeof net.config_error, "there is no %s beside GAME.PAK", P2E_NETCONFIG_FILE);
    else if (bytes < 0)
        snprintf(net.config_error, sizeof net.config_error, "the file cannot be read");
    else
        net.config_ok = p2e_netconfig_parse(&net.config, text, (size_t)length, net.config_error);
    if (net.config_ok)
        printf("P2E net config server=%u.%u.%u.%u:%u ip=%s\n", net.config.server.address[0],
               net.config.server.address[1], net.config.server.address[2], net.config.server.address[3],
               (unsigned)net.config.server.port, net.config.dhcp ? "dhcp" : "fixed");
    else
        printf("P2E net config error=\"%s\"\n", net.config_error);
}

#if P2E_NET_RACE
// The race's client: the world is that of the startup scene, a race of the PAK.
static const char *start_race(P2eWorld *world, P2eNetPlayGame *playing)
{
    if (p2e_netrace_client_init(&net.race, world, net.pak, net.arena, net.arena_size, p2e_behaviours,
                                p2e_behaviour_count) != P2E_OK)
        return "A network race needs a networked race as its first scene";
    *playing = p2e_netrace_playing(&net.race, world);
    return NULL;
}
#elif P2E_FEATURE_3D
enum { ARENA_REPLAY_STEPS = 24, ARENA_REPLAY_US = 4000 };

static int arena_replay_has_time(void)
{
    return GetTimerSystemTime() - net.replay_started < (u64)ARENA_REPLAY_US * kBUSCLK / 1000000u;
}

// The arena's client, with the players the settings name.
static const char *start_arena(P2eWorld *world, P2eNetPlayGame *playing)
{
    static const P2ePredictReplayBudget replay_budget = {ARENA_REPLAY_STEPS, arena_replay_has_time};
    net.actor = net.config_ok && net.config.actor ? net.config.actor : P2E_NETARENA_TEMPLATE_GUEST;
    if (p2e_netarena_client_init(&net.client, world, net.pak, net.arena, net.arena_size, net.actor,
                                 p2e_behaviours, p2e_behaviour_count) != P2E_OK)
        return net.config_ok && net.config.actor ? "NETWORK.CFG actor= names no second player of this scene"
                                                 : "A network game needs a scene with two first-person players";
    // The third and fourth players, in a scene that has them. A server with
    // more players than were bound here is refused snapshot by snapshot.
    const uint64_t third = net.config_ok && net.config.actor3 ? net.config.actor3 : P2E_NETARENA_TEMPLATE_THIRD;
    const uint64_t fourth = net.config_ok && net.config.actor4 ? net.config.actor4 : P2E_NETARENA_TEMPLATE_FOURTH;
    if (p2e_netarena_client_add(&net.client, world, third) == P2E_OK)
        p2e_netarena_client_add(&net.client, world, fourth);
    net.client.predict.budget = &replay_budget;
    *playing = p2e_netarena_playing(&net.client, world);
    return NULL;
}
#endif

#if !P2E_NET_RACE
static const char *start_party(P2eWorld *world, P2eNetPlayGame *playing)
{
    net.actor = net.config_ok && net.config.actor ? net.config.actor : P2E_NETPARTY_TEMPLATE_GUEST;
    if (p2e_netparty_client_init(&net.party, world, net.pak, net.arena, net.arena_size, net.actor,
                                 p2e_behaviours, p2e_behaviour_count) != P2E_OK)
        return net.config_ok && net.config.actor ? "NETWORK.CFG actor= names no second player of this game"
                                                 : "A network game needs a second player in every level";
    *playing = p2e_netparty_playing(&net.party, world);
    return NULL;
}
#endif

// The client of the startup scene.
static const char *start_client(P2eWorld *world)
{
    static const P2eNetPlayHost host = {NULL, open_socket, close_socket, send_datagram, receive_datagram};
    P2eNetPlayGame playing;
    const char *error;
    close_socket(NULL);
    net.world = world;
#if P2E_NET_RACE
    error = start_race(world, &playing);
#elif P2E_FEATURE_3D
    if (net.arena_game) error = start_arena(world, &playing);
    else
#endif
#if !P2E_NET_RACE
    error = start_party(world, &playing);
#endif
    if (error) return error;
    p2e_netplay_init(&net.play, &playing, &host, GetTimerSystemTime());
    p2e_netplay_server(&net.play, net.config_ok ? &net.config.server : NULL);
    return NULL;
}

const char *network_init(const P2ePak *pak, P2eWorld *world, void *arena, size_t arena_size)
{
    net.pak = pak;
    net.arena = arena;
    net.arena_size = arena_size;
    net.said = net.said_match = -1;
#if !P2E_NET_RACE
    net.arena_game = world->scene->section[P2E_SEC_FPS_PLAYER].count != 0;
#endif
    // Below the stack's threads, which run when there is work and then sleep;
    // the game loop never does.
    if (ChangeThreadPriority(GetThreadId(), P2E_MAIN_PRIORITY) < 0) return "Cannot lower the main thread";
    read_config();
    return start_client(world);
}

uint32_t network_scene(void)
{
#if P2E_NET_RACE
    return net.race.want_scene;
#else
#if P2E_FEATURE_3D
    if (net.arena_game) return net.client.want_scene;
#endif
    return net.party.want_scene;
#endif
}

void network_entered(P2eWorld *world)
{
#if P2E_NET_RACE
    // The next track of the server's rotation: the views, and the cars again.
    const P2eResult result = p2e_netrace_client_entered(&net.race, world);
    printf("P2E net entered scene=%u tick=%u result=%u\n", (unsigned)world->scene_entry,
           (unsigned)net.race.link.next_tick, (unsigned)result);
#else
#if P2E_FEATURE_3D
    if (net.arena_game) {
        // The next map of the server's rotation: the views and the players again.
        net.replay_started = GetTimerSystemTime();
        const P2eResult result = p2e_netarena_client_entered(&net.client, world);
        printf("P2E net entered scene=%u tick=%u result=%u\n", (unsigned)world->scene_entry,
               (unsigned)net.client.link.next_tick, (unsigned)result);
        return;
    }
#endif
    p2e_netparty_client_entered(&net.party, world);
    printf("P2E net entered scene=%u tick=%u\n", (unsigned)world->scene_entry, (unsigned)net.party.link.next_tick);
#endif
}

/* --- The adapter ------------------------------------------------------------ */

static int module(void *irx, unsigned size, const char *name)
{
    int status = -1;
    const int id = SifExecModuleBuffer(irx, size, 0, NULL, &status);
    const int ok = id >= 0 && status == 0;
    if (!ok) printf("P2E net module=%s id=%d status=%d\n", name, id, status);
    return ok;
}

// NetManInit waits for its server without end: look for it first.
static int netman_present(void)
{
    static SifRpcClientData_t client ALIGNED(64);
    const u64 deadline = GetTimerSystemTime() + (u64)BIND_SECONDS * kBUSCLK;
    do {
        if (sceSifBindRpc(&client, NETMAN_RPC_NUMBER, SIF_RPC_M_NOWAIT) < 0) return 0;
        while (sceSifCheckStatRpc(&client)) {
            if (GetTimerSystemTime() >= deadline) return 0;
            DelayThread(BIND_US);
        }
        if (client.server) return 1;
        DelayThread(BIND_US);
    } while (GetTimerSystemTime() < deadline);
    return 0;
}

// Loads dev9, netman and smap and starts lwIP. Without an adapter the first two
// or the driver do not stay, which is all that can be told.
static int start_adapter(void)
{
    struct ip4_addr address, mask, gateway;
    if (sbv_patch_enable_lmb() < 0) return 0;
    module(dev9_irx, size_dev9_irx, "dev9"); // a launcher may have left it resident
    if (!module(netman_irx, size_netman_irx, "netman") || !module(smap_irx, size_smap_irx, "smap")) return 0;
    if (!netman_present() || NetManInit() != 0) return 0;
    if (net.config.dhcp) {
        IP4_ADDR(&address, 169, 254, 0, 1); // until a lease replaces it
        IP4_ADDR(&mask, 255, 255, 0, 0);
        IP4_ADDR(&gateway, 0, 0, 0, 0);
    } else {
        const uint8_t *a = net.config.address, *m = net.config.netmask, *g = net.config.gateway;
        IP4_ADDR(&address, a[0], a[1], a[2], a[3]);
        IP4_ADDR(&mask, m[0], m[1], m[2], m[3]);
        IP4_ADDR(&gateway, g[0], g[1], g[2], g[3]);
    }
    return ps2ipInit(&address, &mask, &gateway) == 0;
}

static int set_dhcp(int on)
{
    t_ip_info info;
    char name[] = "sm0";
    if (!ps2ip_getconfig(name, &info)) return 0;
    info.dhcp_enabled = on;
    return ps2ip_setconfig(&info);
}

static P2eNetPlayAddress address(int link_up)
{
    t_ip_info info;
    char name[] = "sm0";
    if (net.adapter != P2E_NETPLAY_ADAPTER_READY) return P2E_NETPLAY_ADDRESS_PENDING;
    if (!net.config.dhcp) return P2E_NETPLAY_ADDRESS_READY;
    if (net.dhcp_off) { // a restart: off this frame, on again the next
        net.dhcp_off = 0;
        return P2E_NETPLAY_ADDRESS_PENDING;
    }
    if (link_up && !net.dhcp_asked) {
        net.dhcp_asked = 1;
        net.dhcp_failed = !set_dhcp(1);
    }
    if (net.dhcp_failed) return P2E_NETPLAY_ADDRESS_FAILED;
    if (!net.dhcp_bound && net.dhcp_asked && net.frames % DHCP_POLL_FRAMES == 0 &&
        ps2ip_getconfig(name, &info) && info.dhcp_status == DHCP_STATE_BOUND && info.ipaddr.s_addr) {
        net.dhcp_bound = 1;
        snprintf(net.lease, sizeof net.lease, "%s", inet_ntoa(info.ipaddr));
    }
    return net.dhcp_bound ? P2E_NETPLAY_ADDRESS_READY : P2E_NETPLAY_ADDRESS_PENDING;
}

/* --- Each frame ------------------------------------------------------------- */

static void retry(void)
{
    const unsigned asks = p2e_netplay_retry(&net.play);
    if (asks & P2E_NETPLAY_RESTART_ADDRESS) {
        set_dhcp(0);
        net.dhcp_off = 1;
        net.dhcp_asked = net.dhcp_bound = net.dhcp_failed = 0;
    }
    if (asks & P2E_NETPLAY_READ_CONFIG) net.config_wanted = 1;
}

static void show(void)
{
    char lines[P2E_NETPLAY_LINES][P2E_NETPLAY_LINE];
    const unsigned count = p2e_netplay_message(&net.play, net.config_error, lines);
    renderer_message(lines[0], P2E_NETPLAY_LINE, count);
}

static void report(void)
{
    const P2eNetPlay *play = &net.play;
    const P2eNetGameClient *link = play->game.link;
    const int changed = net.said != play->state ||
                        (play->game.match && play->game.match->seen && net.said_match != play->game.match->info.state);
    if (sectors_reading()) return; // a line would wait for the read
    if (net.lease[0]) {
        printf("P2E net address=%s\n", net.lease);
        net.lease[0] = 0;
    }
    if (!changed && net.frames % REPORT_FRAMES) return;
    net.said = play->state;
    const P2eNetMatchView *match = play->game.match;
    if (match && match->seen) net.said_match = match->info.state;
    printf("P2E net state=%s frame=%u attempt=%u datagrams=%u dropped=%u tick=%u taken=%u stale=%u rtt=%u match=%s\n",
           p2e_netplay_name((P2eNetPlayState)play->state), net.frames, (unsigned)play->attempts,
           (unsigned)play->datagrams, (unsigned)play->dropped, (unsigned)link->next_tick,
           (unsigned)link->accepted, (unsigned)link->stale, (unsigned)link->rtt_ticks,
           match && match->seen ? p2e_netmatch_state_name(match->info.state) : "none");
}

int network_frame(P2eWorld *world, unsigned buttons)
{
    const unsigned pressed = buttons & ~net.buttons;
    int blocked = 0;
    net.buttons = buttons;
    ++net.frames;
    if ((pressed & (P2E_PAD_START | P2E_PAD_CROSS)) &&
        p2e_netplay_retryable((P2eNetPlayState)net.play.state))
        retry();
    if (net.config_wanted && !sectors_reading()) {
        net.config_wanted = 0;
        read_config();
        // Only before the adapter has started: its address comes from here.
        const char *error = start_client(world);
        if (error) {
            net.config_ok = 0;
            snprintf(net.config_error, sizeof net.config_error, "actor= names no second player");
            start_client(world);
        }
        blocked = 1;
    }
    // Loading the modules takes a moment, so what it is for is on screen first.
    if (net.config_ok && net.adapter == P2E_NETPLAY_ADAPTER_STARTING && net.shown++ == 2) {
        net.adapter = start_adapter() ? P2E_NETPLAY_ADAPTER_READY : P2E_NETPLAY_ADAPTER_FAILED;
        net.started = GetTimerSystemTime();
        blocked = 1;
    }
    const int link_up = net.adapter == P2E_NETPLAY_ADAPTER_READY &&
                        NetManGetGlobalNetIFLinkState() == NETMAN_NETIF_ETH_LINK_STATE_UP;
    if (link_up) net.linked = 1;
    const int settling = net.adapter == P2E_NETPLAY_ADAPTER_READY && !net.linked &&
                         GetTimerSystemTime() - net.started < (u64)LINK_SECONDS * kBUSCLK;
    const P2eNetPlayFacts facts = {settling ? (uint8_t)P2E_NETPLAY_ADAPTER_STARTING : net.adapter,
                                   (uint8_t)link_up, (uint8_t)address(link_up)};
    p2e_netplay_frame(&net.play, GetTimerSystemTime() / (kBUSCLK / 1000), &facts);
#if !P2E_NET_RACE && P2E_FEATURE_3D
    if (net.arena_game && net.client.pending_snapshot) {
        net.replay_started = GetTimerSystemTime();
        p2e_netarena_client_flush(&net.client, world);
    }
#endif
    show();
    report();
    return blocked;
}

void network_tick(P2eWorld *world, const P2eInput *input)
{
    const P2eNetInputSample held = network_held(world, input);
    p2e_netplay_tick(&net.play, GetTimerSystemTime() / (kBUSCLK / 1000), &held);
}

const P2eNetPlay *network_play(void)
{
    return &net.play;
}

#endif
