/* A scripted client with no window, for long and hostile sessions. It is the
 * console's client (p2e/netplay.h, its states and its retry) over a real UDP
 * socket, playing with the scripted hunter or traveller. Built once per game:
 * netplay_arena_bot, and netplay_rpg_bot with BOT_PARTY.
 *
 *   netplay_arena_bot --pak GAME.PAK [--address a.b.c.d] [--port n]
 *     [--check N] [--seed S] [--ticks seconds-to-run]
 *
 * It presses Start, as a player would, when its state has offered that for
 * four seconds. It prints every change of state, a line of counters every ten
 * seconds and, with --check N, what it holds after each snapshot of a tick
 * that divides by N, in the words the server's --check uses. */
#include "host.h"

#include "p2e/netplay.h"
#ifdef BOT_PARTY
#include "p2e/netparty.h"
#include "rpg_bot.h"
#include "rpg_tool.h"
#else
#include "arena_tool.h"
#include "p2e/netarena.h"
#endif

#define RETRY_US 4000000u    /* in a state that can be tried again */
#define RESULT_US 6000000u   /* a result or an ending on show before going on */
#define REPORT_US 10000000u

static P2eWorld world;
static P2eNetPlay play;
static Wire wire;
static P2eUdpEndpoint local_any;
static uint64_t decided_us; /* since when a result or an ending has been up */
static unsigned ready_ticks; /* the arena's ready button, held for a few ticks and let go */
#ifdef BOT_PARTY
static P2eNetPartyClient client;
static RpgBot bot;
static unsigned matches;
static P2ePak pak;
#else
static P2eNetArenaClient client;
static ArenaHunt hunt;
static P2ePak pak;
#endif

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

/* One tick of what the player holds. */
static P2eNetInputSample held_now(uint64_t now)
{
    P2eNetInputSample held;
    int decided;
    memset(&held, 0, sizeof held);
    if (play.state != P2E_NETPLAY_PLAYING) return held;
#ifdef BOT_PARTY
    decided = p2e_var(&world, RPG_V_PLACE) == RPG_ENDING;
#else
    /* The lifecycle: press Start while the ready check waits for this seat, then let go; the rest
     * of the time before and after play the bot stands still. */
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
    decided = p2e_var(&world, ARENA_WINNER_VAR) != 0;
#endif
    if (!decided) {
        decided_us = 0;
#ifdef BOT_PARTY
        return rpg_bot(&bot, &world);
#else
        return arena_hunt(&world, world.view_slot, &hunt);
#endif
    }
    if (!decided_us) {
        decided_us = now;
#ifdef BOT_PARTY
        /* The other rules next time, when it is this one's turn to pick. */
        bot.rules = (uint8_t)(++matches & 1u ? RPG_TURNS : RPG_REAL);
#endif
    }
    /* Press and let go until the next one starts (the party's ending; an arena server starts its own). */
#ifdef BOT_PARTY
    if (now - decided_us >= RESULT_US && (now / 250000u) % 2u) held.buttons = P2E_PAD_CROSS;
#endif
    return held;
}

/* What the client holds of the snapshot just taken. */
static void write_check(void)
{
#ifdef BOT_PARTY
    if (world.pak->entries[world.scene_entry].asset_id != client.latest.scene_id) return;
    p2e_netparty_client_authority(&client, &world);
    rpg_write_state(stdout, client.link.next_tick, &world, &client.game);
#else
    p2e_netarena_client_authority(&client, &world);
    arena_write_client(stdout, &client, &world);
#endif
}

static int start_client(void)
{
#ifdef BOT_PARTY
    if (p2e_netparty_client_init(&client, &world, &pak, host_arena(), P2E_ARENA_BYTES, P2E_NETPARTY_TEMPLATE_GUEST,
                                 p2e_behaviours, p2e_behaviour_count) != P2E_OK) return 0;
    rpg_bot_init(&bot, RPG_REAL);
#else
    if (p2e_netarena_client_init(&client, &world, &pak, host_arena(), P2E_ARENA_BYTES, P2E_NETARENA_TEMPLATE_GUEST,
                                 p2e_behaviours, p2e_behaviour_count) != P2E_OK) return 0;
    if (p2e_netarena_client_add(&client, &world, P2E_NETARENA_TEMPLATE_THIRD) == P2E_OK)
        p2e_netarena_client_add(&client, &world, P2E_NETARENA_TEMPLATE_FOURTH);
#endif
    return 1;
}

int main(int argc, char **argv)
{
    static const P2eNetPlayHost host = {&wire, open_socket, close_socket, wire_send, receive_datagram};
    static const P2eNetPlayFacts facts = {P2E_NETPLAY_ADAPTER_READY, 1, P2E_NETPLAY_ADDRESS_READY};
    const char *path = NULL;
    P2eUdpEndpoint server;
    P2eNetPlayGame playing;
    uint64_t check = 0, seed = 0, seconds = 0, start, next, retry_since = 0, report;
    uint32_t taken = 0;
    int i, state = -1;
#ifndef BOT_PARTY
    unsigned match_state = 99, match_ready = 0;
#endif

    host_begin();
    parse_address("127.0.0.1", &server);
    server.port = NETPLAY_PORT;
    for (i = 1; i + 1 < argc; i += 2) {
        uint64_t number = 0;
        if (!strcmp(argv[i], "--pak")) path = argv[i + 1];
        else if (!strcmp(argv[i], "--address") && parse_address(argv[i + 1], &server)) continue;
        else if (!strcmp(argv[i], "--port") && parse_number(argv[i + 1], 10, 65535, &number))
            server.port = (uint16_t)number;
        else if (!strcmp(argv[i], "--check") && parse_number(argv[i + 1], 10, 86400, &check)) continue;
        else if (!strcmp(argv[i], "--seed") && parse_number(argv[i + 1], 10, UINT64_MAX, &seed)) continue;
        else if (!strcmp(argv[i], "--ticks") && parse_number(argv[i + 1], 10, 86400, &seconds)) continue;
        else break;
    }
    if (i < argc || !path) {
        fprintf(stderr, "usage: netplay_bot --pak <GAME.PAK> [--address a.b.c.d] [--port n] [--check ticks]\n"
                        "       [--seed n] [--ticks seconds]\n");
        return NETPLAY_EXIT_USAGE;
    }
    if (!host_pak(&pak, path) || !start_client()) {
        fprintf(stderr, "error: cannot start the game of %s\n", path);
        return 1;
    }
    if (server.address[0] == 127) {
        local_any = server;
        local_any.port = 0;
    }
#ifdef BOT_PARTY
    playing = p2e_netparty_playing(&client, &world);
#else
    playing = p2e_netarena_playing(&client, &world);
#endif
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
#ifdef BOT_PARTY
        if (client.want_scene != P2E_NONE) {
            if (p2e_world_init(&world, &pak, client.want_scene, host_arena(), P2E_ARENA_BYTES) != P2E_OK) {
                fprintf(stderr, "error: cannot load a scene\n");
                return 1;
            }
            p2e_netparty_client_entered(&client, &world);
            printf("loaded scene %lu at tick %lu\n", (unsigned long)world.scene_entry,
                   (unsigned long)client.link.next_tick);
        }
#endif
#ifndef BOT_PARTY
        if (client.want_scene != P2E_NONE) {
            if (p2e_world_init(&world, &pak, client.want_scene, host_arena(), P2E_ARENA_BYTES) != P2E_OK ||
                p2e_netarena_client_entered(&client, &world) != P2E_OK) {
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
#endif
        if (play.state != state) {
            state = play.state;
            printf("state %s at %llu attempt %lu slot %u tick %lu\n", p2e_netplay_name((P2eNetPlayState)state),
                   (unsigned long long)((now - start) / 1000u), (unsigned long)play.attempts,
                   (unsigned)play.session.player_slot, (unsigned long)client.link.next_tick);
            retry_since = 0;
        }
        if (check && play.state == P2E_NETPLAY_PLAYING && client.link.accepted != taken &&
            client.link.next_tick % check == 0) write_check();
        taken = client.link.accepted;
        if (p2e_netplay_retryable((P2eNetPlayState)play.state)) {
            if (!retry_since) retry_since = now;
            if (now - retry_since >= RETRY_US) {
                printf("retry from %s\n", p2e_netplay_name((P2eNetPlayState)play.state));
                p2e_netplay_retry(&play);
                retry_since = 0;
                taken = 0;
                state = -1;
            }
        }
        held = held_now(now);
        p2e_netplay_tick(&play, now / 1000u, &held);
        world.sound_count = 0; /* no audio device here */
        if (now >= report) {
            report = now + REPORT_US;
            printf("alive at %llu state %s tick %lu taken %lu stale %lu mismatched %lu datagrams %lu dropped %lu\n",
                   (unsigned long long)((now - start) / 1000u), p2e_netplay_name((P2eNetPlayState)play.state),
                   (unsigned long)client.link.next_tick, (unsigned long)client.link.accepted,
                   (unsigned long)client.link.stale, (unsigned long)client.link.mismatched,
                   (unsigned long)play.datagrams, (unsigned long)play.dropped);
        }
    }
    p2e_udp_close(&wire.socket);
    return 0;
}
