/* A scripted client of the networked race with no window, for long and hostile
 * sessions and as the rival of a console in the emulator tests. It is the
 * console's client (p2e/netplay.h: its states and its retry) over a real UDP
 * socket, with the racing profile (p2e/netrace.h) and its pilot at the wheel:
 * the engine's computer driver on the predicted car.
 *
 *   netplay_racing_bot --pak GAME.PAK [--address a.b.c.d] [--port n]
 *     [--seed S] [--ticks seconds-to-run] [--idle yes] [--loss percent] [--check N]
 *
 * It presses Start, as a player would, when the ready check waits for it. It
 * prints every change of state, of the lifecycle, and a line of counters every
 * ten seconds. With --idle it sits in its car and does not drive. */
#include "host.h"

#include "p2e/netplay.h"
#include "p2e/netrace.h"
#include "racing_tool.h"

#define RETRY_US 4000000u
#define REPORT_US 10000000u

static P2eWorld world;
static P2eNetPlay play;
static P2eNetRaceClient client;
static Wire wire;
static P2eUdpEndpoint local_any;
static P2ePak pak;
static unsigned ready_ticks;
static int idle;

static int open_socket(void *context)
{
    (void)context;
    p2e_udp_close(&wire.socket);
    return p2e_udp_open(&wire.socket, &local_any) == P2E_UDP_OK;
}

static void close_socket(void *context)
{
    (void)context;
    p2e_udp_close(&wire.socket);
}

static int receive_datagram(void *context, P2eUdpEndpoint *peer, uint8_t *data, size_t *length)
{
    (void)context;
    return wire_receive(&wire, peer, data, length);
}

static P2eNetInputSample held_now(void)
{
    P2eNetInputSample held;
    memset(&held, 0, sizeof held);
    if (play.state != P2E_NETPLAY_PLAYING) return held;
    if (client.match.seen && client.match.info.state != P2E_NETMATCH_PLAYING) {
        const P2eNetMatchInfo *m = &client.match.info;
        if (m->state == P2E_NETMATCH_READY && !((m->ready >> play.session.player_slot) & 1u) && !ready_ticks)
            ready_ticks = 12;
        if (ready_ticks) {
            --ready_ticks;
            held.buttons = P2E_PAD_START;
        }
        return held;
    }
    ready_ticks = 0;
    if (!idle) p2e_netrace_client_pilot(&client, &world, &held);
    return held;
}

int main(int argc, char **argv)
{
    static const P2eNetPlayHost host = {&wire, open_socket, close_socket, wire_send, receive_datagram};
    static const P2eNetPlayFacts facts = {P2E_NETPLAY_ADAPTER_READY, 1, P2E_NETPLAY_ADDRESS_READY};
    const char *path = NULL;
    P2eUdpEndpoint server;
    P2eNetPlayGame playing;
    uint64_t seed = 0, seconds = 0, loss = 0, check = 0, start, next, retry_since = 0, report;
    uint32_t taken = 0;
    int i, state = -1;
    unsigned match_state = 99, match_ready = 0;

    host_begin();
    parse_address("127.0.0.1", &server);
    server.port = NETPLAY_PORT;
    for (i = 1; i + 1 < argc; i += 2) {
        uint64_t number = 0;
        if (!strcmp(argv[i], "--pak")) path = argv[i + 1];
        else if (!strcmp(argv[i], "--address") && parse_address(argv[i + 1], &server)) continue;
        else if (!strcmp(argv[i], "--port") && parse_number(argv[i + 1], 10, 65535, &number))
            server.port = (uint16_t)number;
        else if (!strcmp(argv[i], "--seed") && parse_number(argv[i + 1], 10, UINT64_MAX, &seed)) continue;
        else if (!strcmp(argv[i], "--ticks") && parse_number(argv[i + 1], 10, 86400, &seconds)) continue;
        else if (!strcmp(argv[i], "--check") && parse_number(argv[i + 1], 10, 86400, &check)) continue;
        else if (!strcmp(argv[i], "--loss") && parse_number(argv[i + 1], 10, 100, &loss)) continue;
        else if (!strcmp(argv[i], "--idle") && !strcmp(argv[i + 1], "yes")) idle = 1;
        else if (!strcmp(argv[i], "--idle") && !strcmp(argv[i + 1], "no")) idle = 0;
        else break;
    }
    if (i < argc || !path) {
        fprintf(stderr, "usage: netplay_racing_bot --pak <GAME.PAK> [--address a.b.c.d] [--port n] [--seed n]\n"
                        "       [--ticks seconds] [--idle yes|no] [--loss percent] [--check ticks]\n");
        return NETPLAY_EXIT_USAGE;
    }
    if (!host_pak(&pak, path) ||
        p2e_netrace_client_init(&client, &world, &pak, host_arena(), P2E_ARENA_BYTES, p2e_behaviours,
                                p2e_behaviour_count) != P2E_OK) {
        fprintf(stderr, "error: cannot start the game of %s\n", path);
        return 1;
    }
    wire.loss = (uint32_t)loss;
    wire.random = (seed + 1u) * UINT64_C(0x9e3779b97f4a7c15);
    if (!wire.random) wire.random = 1;
    if (server.address[0] == 127) {
        local_any = server;
        local_any.port = 0;
    }
    playing = p2e_netrace_playing(&client, &world);
    p2e_netplay_init(&play, &playing, &host, seed ^ host_secret());
    p2e_netplay_server(&play, &server);

    start = next = report = host_us();
    for (;;) {
        const uint64_t now = host_us();
        P2eNetInputSample held;
        if (seconds && now - start >= seconds * 1000000u) break;
        if (now < next) {
            host_sleep();
            continue;
        }
        next = now > next + NETPLAY_CATCH_UP * NETPLAY_TICK_US ? now : next + NETPLAY_TICK_US;
        p2e_netplay_frame(&play, now / 1000u, &facts);
        if (client.want_scene != P2E_NONE) {
            if (p2e_world_init(&world, &pak, client.want_scene, host_arena(), P2E_ARENA_BYTES) != P2E_OK ||
                p2e_netrace_client_entered(&client, &world) != P2E_OK) {
                fprintf(stderr, "error: cannot load a scene\n");
                return 1;
            }
            printf("loaded scene %lu at tick %lu\n", (unsigned long)world.scene_entry,
                   (unsigned long)client.link.next_tick);
        }
        if (client.match.seen &&
            (client.match.info.state != match_state || client.match.info.ready != match_ready)) {
            match_state = client.match.info.state;
            match_ready = client.match.info.ready;
            printf("match %s seated %u ready %u seconds %u at %llu tick %lu\n", p2e_netmatch_state_name(match_state),
                   (unsigned)client.match.info.seated, (unsigned)match_ready, (unsigned)client.match.info.seconds,
                   (unsigned long long)((now - start) / 1000u), (unsigned long)client.link.next_tick);
        }
        if (play.state != state) {
            state = play.state;
            printf("state %s at %llu attempt %lu slot %u tick %lu\n", p2e_netplay_name((P2eNetPlayState)state),
                   (unsigned long long)((now - start) / 1000u), (unsigned long)play.attempts,
                   (unsigned)play.session.player_slot, (unsigned long)client.link.next_tick);
            retry_since = 0;
        }
        if (check && play.state == P2E_NETPLAY_PLAYING && client.link.accepted != taken &&
            client.link.next_tick % check == 0 && client.count && client.ring[client.newest].next_tick == client.link.next_tick)
            racing_write_snapshot(stdout, &client.ring[client.newest]);
        taken = client.link.accepted;
        if (p2e_netplay_retryable((P2eNetPlayState)play.state)) {
            if (!retry_since) retry_since = now;
            if (now - retry_since >= RETRY_US) {
                printf("retry from %s\n", p2e_netplay_name((P2eNetPlayState)play.state));
                p2e_netplay_retry(&play);
                retry_since = 0;
                state = -1;
            }
        }
        held = held_now();
        p2e_netplay_tick(&play, now / 1000u, &held);
        world.sound_count = 0; /* no audio device here */
        if (now >= report) {
            report = now + REPORT_US;
            printf("alive at %llu state %s tick %lu taken %lu stale %lu mismatched %lu datagrams %lu dropped %lu"
                   " lap %ld place %ld replayed %lu most %lu snapped %lu\n",
                   (unsigned long long)((now - start) / 1000u), p2e_netplay_name((P2eNetPlayState)play.state),
                   (unsigned long)client.link.next_tick, (unsigned long)client.link.accepted,
                   (unsigned long)client.link.stale, (unsigned long)client.link.mismatched,
                   (unsigned long)play.datagrams, (unsigned long)play.dropped, (long)p2e_var(&world, 4),
                   (long)p2e_var(&world, 6), (unsigned long)client.stats.replayed,
                   (unsigned long)client.stats.most_replayed, (unsigned long)client.stats.snapped);
        }
    }
    p2e_udp_close(&wire.socket);
    return 0;
}
