/* Test client of the two-player 2D slice: it sends scripted held input and
 * applies snapshots to its own copy of the scene. It draws nothing.
 *
 *   netplay_client --pak GAME.PAK --actor <second actor's entity ID, hex> [...]
 *     [--address 127.0.0.1] [--port 47800 | --port-file <path>]
 *     [--ticks N, 0 = until the server is gone] [--loss percent] [--seed S]
 *     [--script <file> | --pattern walk|idle] [--result <path>]
 *
 * A script is lines of "ticks buttons [left_x left_y [right_x right_y]]":
 * buttons as a P2E_PAD_* mask (0x4020 is right and cross), axes -32767..32767,
 * # starts a comment. After the last line nothing is held.
 *
 * Exit codes: 0 finished, 1 failed, 2 usage, 3 the server changed scene (this
 * client does not follow it yet). */
#include "client_shared.h"

#define OVERALL_US (60u * 1000000u) /* beyond the ticks asked for */

static Wire at_start; /* mark at the first tick played */

static void report(FILE *out, uint64_t us, uint32_t frames)
{
    if (game.have_snapshot) write_state(out, game.next_tick, game.actor_ids, game.position);
    fprintf(out, "player %u inputs %lu snapshots accepted %lu stale %lu mismatched %lu resyncs %lu\n",
            (unsigned)session.player_slot, (unsigned long)frames, (unsigned long)game.accepted,
            (unsigned long)game.stale, (unsigned long)game.mismatched, (unsigned long)game.resyncs);
    fprintf(out, "rtt ticks %u limited samples %lu\n", (unsigned)game.rtt_ticks, (unsigned long)game.rtt_limited);
    write_wire(out, &wire, &at_start, &wire, us);
    fprintf(out, "state bytes session %lu game %lu\n", (unsigned long)sizeof session,
            (unsigned long)sizeof game);
}

int main(int argc, char **argv)
{
    Options o;
    P2ePak pak;
    P2eUdpEndpoint any = {{0, 0, 0, 0}, 0};
    P2eResult result;
    uint64_t now, start, playing_from = 0, next_frame = 0, limit;
    uint32_t frames = 0;

    host_begin();
    if (!parse_options(&o, argc, argv, NETPLAY_SCRIPTED)) {
        fprintf(stderr, "usage: netplay_client --pak <GAME.PAK> --actor <hex id> [--address a.b.c.d]\n"
                        "       [--port n | --port-file path] [--ticks n] [--loss percent] [--seed n]\n"
                        "       [--script file | --pattern walk|idle] [--result path]\n");
        return NETPLAY_EXIT_USAGE;
    }
    if (o.script && !load_script(o.script)) {
        fprintf(stderr, "error: cannot read the script %s\n", o.script);
        return 1;
    }
    if (!host_pak(&pak, o.pak)) return 1;
    result = p2e_netgame_client_init(&game, &world, &pak, host_arena(), P2E_ARENA_BYTES, o.actors, o.actor_count);
    if (result != P2E_OK) {
        fprintf(stderr, "error: cannot start the scene: %s\n", p2e_result_string(result));
        return 1;
    }
    if (o.port_file && !(o.address.port = read_port(o.port_file))) {
        fprintf(stderr, "error: no port in %s\n", o.port_file);
        return 1;
    }
    /* Loopback servers need no other interface opened. */
    if (o.address.address[0] == 127) any = o.address, any.port = 0;
    if (!o.address.port || p2e_udp_open(&wire.socket, &any) != P2E_UDP_OK) {
        fprintf(stderr, "error: cannot open the UDP socket\n");
        return 1;
    }
    wire_seed(&wire, &o, UINT64_C(0x436c69656e74));
    start = host_us();
    /* Fresh per attempt, not secret. */
    if (!p2e_net_client_start(&session, &o.address, (start * UINT64_C(0x9e3779b97f4a7c15)) ^ o.seed ^ 1u,
                              p2e_netgame_fingerprint(&pak), start / 1000u)) return 1;
    limit = OVERALL_US + (uint64_t)o.ticks * NETPLAY_TICK_US;

    for (;;) {
        now = host_us();
        receive(now);
        p2e_net_client_poll(&session, now / 1000u, wire_send, &wire);
        if (game.status == P2E_NETGAME_SCENE_CHANGED) {
            fprintf(stderr, "stopped: the server changed scene, which this client does not follow\n");
            return NETPLAY_EXIT_SCENE;
        }
        if (o.ticks && game.have_snapshot && game.next_tick >= o.ticks) break;
        if (session.phase == P2E_NET_REJECTED) {
            fprintf(stderr, "error: rejected: %s\n",
                    session.reason == P2E_NET_CONTENT_MISMATCH ? "different content" : "server full");
            return 1;
        }
        if (session.phase == P2E_NET_EXPIRED) {
            if (!o.ticks && game.have_snapshot) break; /* the server has gone */
            fprintf(stderr, "error: no answer from the server\n");
            return 1;
        }
        if (o.ticks && now - start >= limit) {
            fprintf(stderr, "error: tick %lu not reached in time\n", (unsigned long)o.ticks);
            return 1;
        }
        if (session.phase == P2E_NET_ESTABLISHED && game.have_snapshot) {
            unsigned ran = 0;
            if (!playing_from) {
                playing_from = next_frame = now;
                at_start = wire;
            }
            while (now >= next_frame && ran++ < NETPLAY_CATCH_UP) {
                P2eNetInputSample held = held_at(&o, frames);
                p2e_netgame_client_send(&game, &session, now / 1000u, &held, wire_send, &wire);
                ++frames;
                next_frame += NETPLAY_TICK_US;
            }
            if (now > next_frame + NETPLAY_CATCH_UP * NETPLAY_TICK_US) next_frame = now;
        }
        host_sleep();
    }

    report(stdout, playing_from ? now - playing_from : 0, frames);
    if (o.result) {
        FILE *out = fopen(o.result, "w");
        if (!out) {
            fprintf(stderr, "error: cannot write %s\n", o.result);
            return 1;
        }
        report(out, playing_from ? now - playing_from : 0, frames);
        if (!close_output(out, o.result)) return 1;
    }
    p2e_udp_close(&wire.socket);
    return 0;
}
