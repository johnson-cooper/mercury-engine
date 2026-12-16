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
#include "host.h"

#define SCRIPT_LINES 256u
#define OVERALL_US (60u * 1000000u) /* beyond the ticks asked for */

typedef struct Step {
    uint32_t ticks;
    P2eNetInputSample held;
} Step;

static Step script[SCRIPT_LINES];
static unsigned script_length;
static P2eNetClient session;
static P2eNetGameClient game;
static P2eWorld world;
static Wire wire, at_start; /* mark at the first tick played */

/* 1 for a complete line, 0 for clean EOF, -1 for a malformed line or read error. */
static int read_line(FILE *file, char *line, size_t capacity)
{
    size_t length = 0;
    int ch;
    while ((ch = fgetc(file)) != EOF && ch != '\n') {
        if (!ch || length == capacity - 1u) return -1;
        line[length++] = (char)ch;
    }
    if (ch == EOF && ferror(file)) return -1;
    line[length] = '\0';
    return ch != EOF || length != 0;
}

static int parse_axis(const char *text, int16_t *axis)
{
    int negative = *text == '-';
    uint64_t magnitude;
    if (negative || *text == '+') ++text;
    if (!parse_number(text, 10, 32767, &magnitude)) return 0;
    *axis = (int16_t)(negative ? -(int)magnitude : (int)magnitude);
    return 1;
}

static int parse_step(char *line, Step *step)
{
    static const char whitespace[] = " \t\r\v\f";
    char *comment = strchr(line, '#');
    const char *token[6];
    uint64_t ticks, buttons;
    unsigned fields = 0;
    if (comment) *comment = '\0';
    line = strtok(line, whitespace);
    while (line && fields < 6) {
        token[fields++] = line;
        line = strtok(NULL, whitespace);
    }
    if (!fields) return 0;
    if (line || (fields != 2 && fields != 4 && fields != 6) ||
        !parse_number(token[0], 10, UINT32_MAX, &ticks) || !ticks ||
        !parse_number(token[1], 0, UINT16_MAX, &buttons) || (buttons & ~UINT64_C(0xfcf9))) return -1;
    if (fields >= 4 && (!parse_axis(token[2], &step->held.left_x) ||
                        !parse_axis(token[3], &step->held.left_y))) return -1;
    if (fields == 6 && (!parse_axis(token[4], &step->held.right_x) ||
                        !parse_axis(token[5], &step->held.right_y))) return -1;
    step->ticks = (uint32_t)ticks;
    step->held.buttons = (uint16_t)buttons;
    return 1;
}

static int load_script(const char *path)
{
    char line[256];
    FILE *file = fopen(path, "rb");
    int read;
    if (!file) return 0;
    while ((read = read_line(file, line, sizeof line)) == 1) {
        Step step = {0};
        int parsed = parse_step(line, &step);
        if (!parsed) continue;
        if (parsed < 0 || script_length == SCRIPT_LINES) break;
        script[script_length++] = step;
    }
    return fclose(file) == 0 && read == 0;
}

/* The held state on the `frame`th tick this client sends. */
static P2eNetInputSample held_at(const Options *o, uint32_t frame)
{
    P2eNetInputSample held = {0};
    uint32_t at = frame % 180u;
    unsigned i;
    if (o->script) {
        for (i = 0; i < script_length; ++i) {
            if (frame < script[i].ticks) return script[i].held;
            frame -= script[i].ticks;
        }
        return held;
    }
    if (!strcmp(o->pattern, "idle")) return held;
    /* The two players set off towards each other's side and come half back. */
    if (at < 70) held.buttons = session.player_slot ? P2E_PAD_LEFT : P2E_PAD_RIGHT;
    else if (at >= 90 && at < 130) held.buttons = session.player_slot ? P2E_PAD_RIGHT : P2E_PAD_LEFT;
    if (at >= 40 && at < 50) held.buttons |= P2E_PAD_CROSS;
    return held;
}

static void receive(uint64_t now_us)
{
    uint8_t data[P2E_NET_MAX_BYTES];
    P2eUdpEndpoint peer;
    size_t length;
    unsigned n;
    for (n = 0; n < NETPLAY_DRAIN; ++n) {
        P2eNetSnapshot snapshot;
        int got = wire_receive(&wire, &peer, data, &length);
        if (!got) break;
        if (got < 0) continue;
        if (p2e_net_client_receive_snapshot(&session, now_us / 1000u, &peer, data, length,
                                            &snapshot) != P2E_NET_DELIVERED) continue;
        /* Tick 0 is the server waiting for players: nothing to follow yet. */
        if (!game.have_snapshot && !snapshot.next_tick) continue;
        if (p2e_netgame_client_snapshot_acked(&game, &snapshot, &session.snapshot_ack))
            p2e_netgame_client_apply(&game, &world);
    }
}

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

/* The port a server started alongside has written; 0 if none appears. */
static uint16_t read_port(const char *path)
{
    uint64_t start = host_us();
    do {
        FILE *file = fopen(path, "r");
        if (file) {
            char line[32];
            uint64_t port = 0;
            int got = read_line(file, line, sizeof line) == 1 &&
                      parse_number(line, 10, UINT16_MAX, &port) && port &&
                      fgetc(file) == EOF && !ferror(file);
            fclose(file);
            if (got) return (uint16_t)port;
        }
        host_sleep();
    } while (host_us() - start < 10u * 1000000u);
    return 0;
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
    if (!parse_options(&o, argc, argv, 1)) {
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
