/* Dedicated server of the arena (contract C14), built with the arena template's
 * script. It alone runs the rules and the life of the match: waiting for
 * players, an optional ready check, a countdown, play, results, and the next
 * map of a rotation (p2e/netmatch.h). One to four people join, drones take the
 * other sides.
 *
 *   netplay_arena_server --pak GAME.PAK | --config server.cfg [options]
 *     [--actor <player 2's ID, hex> [...3, ...4]] [--address 127.0.0.1] [--port 47800, 0 = any]
 *     [--port-file <path>] [--players 1..4] [--min-players n] [--rotation 1,2] [--score-limit n]
 *     [--time-limit s] [--ready yes|no] [--countdown s] [--results s] [--join-wait s]
 *     [--rejoin s] [--log path] [--log-bytes n] [--stats s] [--check ticks]
 *     [--ticks N, 0 = no limit] [--after-result N] [--result <path>] [--join seconds, 30, 0 = for ever]
 *     [--loss percent] [--seed S]
 *
 * The command line wins over the file (p2e/srvconfig.h documents its keys). At
 * the tick limit, or N ticks after the first winner with --after-result, it
 * repeats the final snapshot for a second, prints and exits. */
#include "host.h"

#include "arena_tool.h"
#include "p2e/netarena.h"
#include "serverlog.h"

#define KEEPALIVE_US (1000000u / P2E_NETGAME_SNAPSHOT_HZ)
#define LINGER_US 1000000u

static P2eNetServer session;
static P2eNetArenaServer game;
static Wire wire, at_start, at_finish;
static uint64_t step_total_us, step_worst_us;
static Times tick_times, interval_times; /* a step and, when due, its snapshot */
static uint32_t steps, largest_snapshot;
static ServerLog server_log;

/* Per seat: bytes sent to it and taken from it (INPUT datagrams that were delivered), and the
 * session it held at the last look, for the log's joins and leaves. */
static uint64_t seat_out[P2E_ACTOR_SLOTS], seat_in[P2E_ACTOR_SLOTS];
static uint32_t seat_session[P2E_ACTOR_SLOTS];
static uint64_t seat_since_us[P2E_ACTOR_SLOTS];

static unsigned established(void)
{
    unsigned i, count = 0;
    for (i = 0; i < P2E_ACTOR_SLOTS; ++i) count += session.slots[i].established != 0;
    return count;
}

static void sync_slots(void)
{
    unsigned i;
    for (i = 0; i < P2E_ACTOR_SLOTS; ++i)
        p2e_netarena_server_slot(&game, i, session.slots[i].established ? session.slots[i].session : 0);
}

/* Joins and leaves, from the seats' sessions. A seat that had a player and now has none was
 * silent for the whole rejoin time; one that has a player now took the seat free. */
static void watch_seats(uint64_t now_us)
{
    unsigned i;
    for (i = 0; i < game.players; ++i) {
        const uint32_t now = session.slots[i].established ? session.slots[i].session : 0u;
        if (now == seat_session[i]) continue;
        if (seat_session[i])
            log_line(&server_log, now_us, "leave seat %u: no datagram for %lu s, the seat is free (state %s)", i,
                     (unsigned long)(session.idle_ms ? session.idle_ms : P2E_NET_IDLE_MS) / 1000ul,
                     p2e_netmatch_state_name(game.match.state));
        if (now)
            log_line(&server_log, now_us, "join seat %u%s: %u of %u seated (state %s)", i,
                     seat_since_us[i] ? ", after the seat was free" : "", established(), (unsigned)game.players,
                     p2e_netmatch_state_name(game.match.state));
        if (!now) seat_since_us[i] = now_us;
        seat_session[i] = now;
    }
}

static void publish(uint64_t now_us)
{
    static P2eNetWorldSnapshot snapshot;
    unsigned i;
    if (!p2e_netarena_server_snapshot(&game, &snapshot)) return;
    for (i = 0; i < P2E_ACTOR_SLOTS; ++i) {
        const uint64_t before = wire.sent_bytes;
        const uint32_t sequence = session.slots[i].next_sequence;
        if (p2e_net_server_send_world(&session, now_us / 1000u, i, &snapshot, wire_send, &wire) == P2E_NET_SENT)
            p2e_netarena_server_sent(&game, i, sequence, snapshot.next_tick);
        if (wire.sent_bytes - before > largest_snapshot) largest_snapshot = (uint32_t)(wire.sent_bytes - before);
        seat_out[i] += wire.sent_bytes - before;
    }
}

static void receive(uint64_t now_us)
{
    uint8_t data[P2E_NET_MAX_BYTES];
    P2eUdpEndpoint peer;
    size_t length;
    unsigned n;
    for (n = 0; n < NETPLAY_DRAIN; ++n) {
        P2eNetInput input;
        unsigned slot;
        int got = wire_receive(&wire, &peer, data, &length);
        if (!got) break;
        if (got < 0) continue;
        if (p2e_net_server_receive_input(&session, now_us / 1000u, game.tick, &peer, data, length,
                                         wire_send, &wire, &slot, &input) == P2E_NET_DELIVERED) {
            sync_slots();
            seat_in[slot] += length;
            p2e_netarena_server_input(&game, slot, &input, &session.slots[slot].input_ack);
        }
    }
}

/* One line of counters, for a run that is watched or stopped from outside. */
static void counters(void)
{
    printf("stats tick %lu seated %u state %s ", (unsigned long)game.tick, established(),
           p2e_netmatch_state_name(game.match.state));
    times_write(stdout, &tick_times);
    printf(" received %lu bytes %llu sent %lu bytes %llu bad %lu refused %lu omitted %lu restarts %lu\n",
           (unsigned long)wire.received, (unsigned long long)wire.received_bytes, (unsigned long)wire.sent,
           (unsigned long long)wire.sent_bytes, (unsigned long)wire.bad, (unsigned long)wire.refused,
           (unsigned long)game.omitted_entities, (unsigned long)game.scene_changes);
}

/* The log's summary of the last interval: tick times, bandwidth each way and per seat, what was
 * lost or refused, and the server's memory. */
static void summarize(uint64_t now_us, const Wire *from, const uint64_t *out_from, const uint64_t *in_from,
                      uint64_t interval_us)
{
    const double seconds = interval_us ? (double)interval_us / 1e6 : 1.0;
    char per_seat[P2E_ACTOR_SLOTS * 40u] = "";
    unsigned i;
    for (i = 0; i < game.players; ++i) {
        char one[40];
        snprintf(one, sizeof one, " seat%u %.0f/%.0f", i, (double)(seat_out[i] - out_from[i]) / seconds,
                 (double)(seat_in[i] - in_from[i]) / seconds);
        strncat(per_seat, one, sizeof per_seat - strlen(per_seat) - 1u);
    }
    log_line(&server_log, now_us,
             "stats state %s seated %u tick us p50 %lu p95 %lu p99 %lu worst %lu over %lu | bytes/s out %.0f in %.0f"
             " (per seat out/in:%s) | datagrams lost %lu refused %lu bad %lu | memory %lu KiB",
             p2e_netmatch_state_name(game.match.state), established(), (unsigned long)times_at(&interval_times, 50),
             (unsigned long)times_at(&interval_times, 95), (unsigned long)times_at(&interval_times, 99),
             (unsigned long)interval_times.worst, (unsigned long)interval_times.count,
             (double)(wire.sent_bytes - from->sent_bytes) / seconds,
             (double)(wire.received_bytes - from->received_bytes) / seconds, per_seat,
             (unsigned long)(wire.lost - from->lost), (unsigned long)(wire.refused - from->refused),
             (unsigned long)(wire.bad - from->bad), host_memory_kib());
}

static void report(FILE *out, uint64_t us)
{
    unsigned i;
    arena_write_server(out, &game);
    for (i = 0; i < game.players; ++i) {
        const P2eNetGameSlotCounters *c = &game.slots[i].count;
        fprintf(out, "slot %u accepted %lu duplicate %lu old %lu early %lu applied %lu repeated %lu neutral %lu\n",
                i, (unsigned long)c->accepted, (unsigned long)c->duplicate, (unsigned long)c->old,
                (unsigned long)c->early, (unsigned long)c->applied, (unsigned long)c->repeated,
                (unsigned long)c->neutral);
    }
    fprintf(out, "snapshot bytes at most %lu entities at most %lu omitted %lu restarts %lu\n",
            (unsigned long)largest_snapshot, (unsigned long)game.most_entities,
            (unsigned long)game.omitted_entities, (unsigned long)game.scene_changes);
    fprintf(out, "match: %lu begun, %lu finished, %lu timed out, %lu cancelled, %lu abandoned, %lu maps entered\n",
            (unsigned long)game.match.number, (unsigned long)game.match.finished, (unsigned long)game.match.timed_out,
            (unsigned long)game.match.cancelled, (unsigned long)game.match.abandoned, (unsigned long)game.loads);
    fprintf(out, "step us average %.1f worst %lu over %lu ticks\n",
            steps ? (double)step_total_us / steps : 0.0, (unsigned long)step_worst_us, (unsigned long)steps);
    times_write(out, &tick_times);
    fprintf(out, "\n");
    fprintf(out, "shots %lu rewound %lu limited %lu at most %lu ticks, boxes followed %lu omitted %lu\n",
            (unsigned long)game.lag.stats.shots, (unsigned long)game.lag.stats.rewound,
            (unsigned long)game.lag.stats.limited, (unsigned long)game.lag.stats.most_ticks,
            (unsigned long)game.lag.count, (unsigned long)game.lag.stats.omitted);
    write_wire(out, &wire, &at_start, &at_finish, us);
    fprintf(out, "state bytes slot %lu + %lu, server %lu + %lu, arena %lu\n",
            (unsigned long)sizeof(P2eNetSlot), (unsigned long)sizeof(P2eNetGameSlot),
            (unsigned long)sizeof session, (unsigned long)sizeof game,
            (unsigned long)p2e_pak_world_memory(game.pak));
}

/* The PAK entry of the nth scene, 1 based, in the order the rotation uses: the startup scene
 * first, then the others as the PAK lists them. P2E_NONE past the last. */
static uint32_t scene_entry_of(const P2ePak *pak, uint32_t number)
{
    uint32_t i, seen = 1;
    if (number == 1) return pak->header->startup_scene;
    for (i = 0; i < pak->header->asset_count; ++i) {
        if (pak->entries[i].type != P2E_ASSET_SCENE || i == pak->header->startup_scene) continue;
        if (++seen == number) return i;
    }
    return P2E_NONE;
}

static void log_scenes(const P2ePak *pak, uint64_t now_us)
{
    uint32_t n;
    for (n = 1; n <= P2E_SRV_ROTATION * 8u; ++n) {
        const uint32_t entry = scene_entry_of(pak, n);
        if (entry == P2E_NONE) break;
        log_line(&server_log, now_us, "scene %lu is PAK entry %lu%s", (unsigned long)n, (unsigned long)entry,
                 n == 1 ? " (the startup scene)" : "");
    }
}

static void log_match(uint64_t now_us, unsigned previous_state, uint32_t previous_results, uint32_t previous_loads)
{
    if (game.results != previous_results) {
        const P2eNetArenaResult *r = &game.result;
        log_line(&server_log, now_us,
                 "match %lu ended on map %lu (scene entry %lu) after %.1f s%s: scores %ld %ld %ld %ld, winner %ld",
                 (unsigned long)r->number, (unsigned long)r->map + 1ul, (unsigned long)r->scene_entry,
                 (double)r->ticks / 60.0, r->timed_out ? " (time limit)" : "", (long)r->scores[0],
                 (long)r->scores[1], (long)r->scores[2], (long)r->scores[3],
                 (long)(r->winner == P2E_NETARENA_DRAW ? -1 : r->winner));
    }
    if (game.loads != previous_loads && game.loads > 1)
        log_line(&server_log, now_us, "rotation: map %lu of %lu (scene entry %lu) is loaded",
                 (unsigned long)game.match.map + 1ul, (unsigned long)game.match.config.maps,
                 (unsigned long)game.rotation[game.match.map]);
    if (game.match.state != previous_state) {
        if (game.match.state == P2E_NETMATCH_PLAYING)
            log_line(&server_log, now_us, "match %lu begins on map %lu with %u of %u seated", (unsigned long)game.match.number,
                     (unsigned long)game.match.map + 1ul, established(), (unsigned)game.players);
        else if (previous_state == P2E_NETMATCH_COUNTDOWN && game.match.state != P2E_NETMATCH_PLAYING)
            log_line(&server_log, now_us, "the countdown was stopped (state %s)", p2e_netmatch_state_name(game.match.state));
        else
            log_line(&server_log, now_us, "state %s (%u seated, ready mask %u)", p2e_netmatch_state_name(game.match.state),
                     established(), (unsigned)game.match.ready);
    }
}

int main(int argc, char **argv)
{
    Options o;
    P2ePak pak;
    P2eNetArenaConfig config = {0};
    P2eNetMatchConfig match = {0};
    P2eUdpEndpoint local;
    P2eResult result;
    uint32_t rotation[P2E_NETMATCH_MAPS];
    uint64_t now, start, next_step = 0, next_keepalive, finish = 0, stepped_from = 0, dropped_ticks = 0;
    uint64_t next_stats, stats_from_us;
    uint64_t out_from[P2E_ACTOR_SLOTS] = {0}, in_from[P2E_ACTOR_SLOTS] = {0};
    Wire stats_from;
    uint32_t last_tick = 0;
    int begun = 0;
    unsigned i;

    host_begin();
    if (!parse_options(&o, argc, argv, NETPLAY_ARENA_SERVER)) {
        if (o.config_failed) return 1;
        fprintf(stderr, "usage: netplay_arena_server --pak <GAME.PAK> | --config <server.cfg> [--actor <hex id>]\n"
                        "       [--address a.b.c.d] [--port n] [--port-file path] [--players 1..4] [--min-players n]\n"
                        "       [--rotation 1,2] [--score-limit n] [--time-limit s] [--ready yes|no] [--countdown s]\n"
                        "       [--results s] [--join-wait s] [--rejoin s] [--log path] [--log-bytes n] [--ticks n]\n"
                        "       [--loss percent] [--seed n] [--result path] [--join seconds] [--after-result ticks]\n"
                        "       [--stats s] [--check ticks]\n");
        return NETPLAY_EXIT_USAGE;
    }
    start = host_us();
    if (!log_open(&server_log, o.log, o.log_bytes, start)) {
        fprintf(stderr, "error: cannot write the log %s\n", o.log ? o.log : "");
        return 1;
    }
    if (!host_pak(&pak, o.pak)) return 1;
    /* The rotation: scene numbers to PAK entries. */
    if (!o.rotation_count) {
        o.rotation[0] = 1;
        o.rotation_count = 1;
    }
    for (i = 0; i < o.rotation_count; ++i) {
        rotation[i] = scene_entry_of(&pak, o.rotation[i]);
        if (rotation[i] == P2E_NONE) {
            fprintf(stderr, "error: rotation names scene %lu, and the PAK has fewer scenes\n", (unsigned long)o.rotation[i]);
            return 1;
        }
    }
    match.seats = (uint8_t)o.players;
    match.min_players = (uint8_t)o.min_players;
    match.ready_required = (uint8_t)o.ready;
    match.maps = (uint8_t)o.rotation_count;
    match.join_ticks = o.join_wait * P2E_NETMATCH_HZ;
    match.countdown_ticks = o.countdown * P2E_NETMATCH_HZ;
    match.results_ticks = o.results * P2E_NETMATCH_HZ;
    match.limit_ticks = o.time_limit * P2E_NETMATCH_HZ;
    config.pak = &pak;
    config.arena = host_arena();
    config.arena_size = P2E_ARENA_BYTES;
    config.guest_id = o.actors[0];
    config.more_ids[0] = o.actor_count > 1 ? o.actors[1] : P2E_NETARENA_TEMPLATE_THIRD;
    config.more_ids[1] = o.actor_count > 2 ? o.actors[2] : P2E_NETARENA_TEMPLATE_FOURTH;
    config.behaviours = p2e_behaviours;
    config.behaviour_count = p2e_behaviour_count;
    config.players = o.players;
    config.match = &match;
    config.rotation = rotation;
    config.score_limit = o.score_limit;
    result = p2e_netarena_server_init(&game, &config);
    if (result != P2E_OK) {
        if (o.min_players > o.players)
            fprintf(stderr, "error: min_players is more than players\n");
        else if (result == P2E_ERR_FORMAT)
            fprintf(stderr, "error: the rotation has a scene that is not an arena map of this PAK, or a player "
                            "entity is missing: %s\n", p2e_result_string(result));
        else
            fprintf(stderr, "error: cannot start the scene: %s\n", p2e_result_string(result));
        return 1;
    }
    if (game.unbound_scripts)
        fprintf(stderr, "warning: %lu scripts have no behaviour in this server and do nothing\n",
                (unsigned long)game.unbound_scripts);
    if (!p2e_net_server_init(&session, o.players, p2e_netarena_fingerprint(&pak),
                             P2E_NETGAME_SIMULATION_HZ, P2E_NETGAME_SNAPSHOT_HZ)) return 1;
    session.secret = host_secret();
    if (o.rejoin) session.idle_ms = o.rejoin * 1000u;
    wire_seed(&wire, &o, 0);
    if (p2e_udp_open(&wire.socket, &o.address) != P2E_UDP_OK ||
        p2e_udp_local(&wire.socket, &local) != P2E_UDP_OK) {
        fprintf(stderr, "error: cannot open the UDP socket\n");
        return 1;
    }
    if (o.port_file && !write_port(o.port_file, local.port)) {
        fprintf(stderr, "error: cannot write %s\n", o.port_file);
        return 1;
    }
    printf("listening on %u.%u.%u.%u:%u for %lu players\n", local.address[0], local.address[1], local.address[2],
           local.address[3], local.port, (unsigned long)o.players);
    log_line(&server_log, start,
             "start: port %u, %lu seats (at least %lu), rotation of %lu, score limit %lu, time limit %lu s, ready %s, "
             "countdown %lu s, results %lu s, join wait %lu s, rejoin %lu s",
             (unsigned)local.port, (unsigned long)o.players, (unsigned long)(o.min_players ? o.min_players : o.players),
             (unsigned long)o.rotation_count, (unsigned long)o.score_limit, (unsigned long)o.time_limit,
             o.ready ? "required" : "off", (unsigned long)o.countdown, (unsigned long)o.results,
             (unsigned long)o.join_wait, (unsigned long)(o.rejoin ? o.rejoin : P2E_NET_IDLE_MS / 1000u));
    log_scenes(&pak, start);

    last_tick = o.ticks;
    next_keepalive = host_us();
    next_stats = start + (uint64_t)(o.stats ? o.stats : 10u) * 1000000u;
    stats_from = wire;
    stats_from_us = start;
    stepped_from = next_step = start;
    at_start = wire;
    for (;;) {
        unsigned ran = 0;
        now = host_us();
        receive(now);
        p2e_net_server_expire(&session, now / 1000u);
        sync_slots();
        watch_seats(now);
        if (!begun && game.match.state == P2E_NETMATCH_PLAYING) {
            begun = 1;
            at_start = wire;
            stepped_from = now;
        }
        if (!begun && o.join && now - start >= (uint64_t)o.join * 1000000u) {
            fprintf(stderr, "error: only %u of %lu players joined\n", established(), (unsigned long)o.players);
            log_line(&server_log, now, "stop: only %u of %lu players joined in %lu s", established(),
                     (unsigned long)o.players, (unsigned long)o.join);
            log_close(&server_log);
            return 1;
        }
        while (!finish && now >= next_step && ran++ < NETPLAY_CATCH_UP) {
            const uint64_t before = host_us();
            const unsigned was = game.match.state;
            const uint32_t was_results = game.results, was_loads = game.loads;
            uint64_t took;
            result = p2e_netarena_server_step(&game);
            took = host_us() - before;
            step_total_us += took;
            if (took > step_worst_us) step_worst_us = took;
            ++steps;
            if (result != P2E_OK) {
                fprintf(stderr, "error: stopped at tick %lu: %s\n", (unsigned long)game.tick,
                        p2e_result_string(result));
                log_line(&server_log, now, "stop: error at tick %lu: %s", (unsigned long)game.tick,
                         p2e_result_string(result));
                log_close(&server_log);
                return 1;
            }
            log_match(now, was, was_results, was_loads);
            next_step += NETPLAY_TICK_US;
            if (o.after_result && game.results && (!last_tick || last_tick > game.tick + o.after_result))
                last_tick = game.tick + o.after_result;
            if (last_tick && game.tick == last_tick) {
                finish = now + LINGER_US;
                at_finish = wire;
                next_keepalive = now;
            } else if (p2e_netarena_server_snapshot_due(&game)) {
                publish(now);
            }
            times_add(&tick_times, host_us() - before);
            times_add(&interval_times, host_us() - before);
            if (o.check && game.tick % o.check == 0) arena_write_server(stdout, &game);
        }
        /* Too far behind to catch up: give the lost time up and count it. */
        if (!finish && now > next_step + NETPLAY_CATCH_UP * NETPLAY_TICK_US) {
            dropped_ticks += (now - next_step) / NETPLAY_TICK_US;
            next_step = now;
        }
        /* After the end nothing steps: repeat the state so idle clients stay and late ones get the final one. */
        if (finish && now >= next_keepalive) {
            publish(now);
            next_keepalive = now + KEEPALIVE_US;
        }
        if (finish && now >= finish) break;
        if (now >= next_stats && (o.stats || server_log.file)) {
            if (o.stats) counters();
            summarize(now, &stats_from, out_from, in_from, now - stats_from_us);
            stats_from = wire;
            stats_from_us = now;
            memcpy(out_from, seat_out, sizeof out_from);
            memcpy(in_from, seat_in, sizeof in_from);
            memset(&interval_times, 0, sizeof interval_times);
            next_stats = now + (uint64_t)(o.stats ? o.stats : 10u) * 1000000u;
        }
        host_sleep();
    }

    report(stdout, finish - LINGER_US - stepped_from);
    printf("ticks given up %lu\n", (unsigned long)dropped_ticks);
    log_line(&server_log, now, "stop: tick limit reached at tick %lu; %lu matches finished, %lu ticks given up",
             (unsigned long)game.tick, (unsigned long)game.match.finished, (unsigned long)dropped_ticks);
    if (o.result) {
        FILE *out = fopen(o.result, "w");
        if (!out) {
            fprintf(stderr, "error: cannot write %s\n", o.result);
            return 1;
        }
        report(out, finish - LINGER_US - stepped_from);
        if (!close_output(out, o.result)) return 1;
    }
    log_close(&server_log);
    p2e_udp_close(&wire.socket);
    return 0;
}
