/* Dedicated server of the co-op role-playing game (contract C24), built with the
 * template's script. It alone runs the rules; two people join.
 *
 *   netplay_rpg_server --pak GAME.PAK | --config server.cfg [--address 127.0.0.1] [--port 47800, 0 = any]
 *     [--port-file <path>] [--ticks N, 0 = no limit] [--loss percent] [--seed S]
 *     [--result <path>] [--join seconds, 30, 0 = for ever] [--after-result N]
 *
 * It starts once both are established. A player silent for five seconds loses
 * the seat: the other plays on, and whoever joins takes the seat and the whole
 * state. With nobody seated the game waits. At the tick limit, or N ticks after
 * the ending is reached with --after-result, it repeats the final snapshot for a
 * second, prints and exits. */
#include "host.h"

#include "rpg_tool.h"

#define KEEPALIVE_US (1000000u / P2E_NETGAME_SNAPSHOT_HZ)
#define LINGER_US 1000000u
#define PLACE_VAR 9
#define CHESTS_VAR 5
#define BEATEN_VAR 6
#define FALLS_VAR 10
#define PLACE_ENDING 4

static P2eNetServer session;
static P2eNetPartyServer game;
static Wire wire, at_start, at_finish;
static uint64_t step_total_us, step_worst_us;
static Times tick_times; /* a step and, when due, its snapshot */
static uint32_t steps, largest_snapshot, snapshots[P2E_NET_PARTY_PLAYERS];

static unsigned established(void)
{
    unsigned i, count = 0;
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i) count += session.slots[i].established != 0;
    return count;
}

static void sync_slots(void)
{
    static uint32_t held[P2E_NET_PARTY_PLAYERS];
    unsigned i;
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i) {
        const uint32_t now = session.slots[i].established ? session.slots[i].session : 0;
        if (now != held[i]) printf("seat %u %s at tick %lu\n", i + 1, now ? "taken" : "free", (unsigned long)game.tick);
        held[i] = now;
        p2e_netparty_server_slot(&game, i, now);
    }
}

static void publish(uint64_t now_us)
{
    static P2eNetParty snapshot;
    unsigned i;
    if (!p2e_netparty_server_snapshot(&game, &snapshot)) return;
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i) {
        const uint64_t before = wire.sent_bytes;
        if (p2e_net_server_send_party(&session, now_us / 1000u, i, &snapshot, wire_send, &wire) == P2E_NET_SENT)
            ++snapshots[i];
        if (wire.sent_bytes - before > largest_snapshot) largest_snapshot = (uint32_t)(wire.sent_bytes - before);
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
            p2e_netparty_server_input(&game, slot, &input);
        }
    }
}

/* A line when the party gets somewhere, for whoever is watching. */
static void progress(void)
{
    static int32_t last[5];
    const int32_t now[5] = {game.game.var[PLACE_VAR], game.game.var[CHESTS_VAR], game.game.var[BEATEN_VAR],
                            game.game.var[FALLS_VAR], game.game.stages[0]};
    if (!memcmp(now, last, sizeof now)) return;
    memcpy(last, now, sizeof now);
    printf("tick %lu place %ld chests %ld beaten %ld falls %ld quest %ld health %ld %ld\n", (unsigned long)game.tick,
           (long)now[0], (long)now[1], (long)now[2], (long)now[3], (long)now[4], (long)game.game.var[1],
           (long)game.game.var[29]);
}

/* One line of counters, for a run that is watched or stopped from outside. */
static void counters(const char *state)
{
    printf("stats tick %lu seated %u ", (unsigned long)game.tick, established());
    printf("state %s ", state);
    times_write(stdout, &tick_times);
    printf(" received %lu bytes %llu sent %lu bytes %llu bad %lu refused %lu omitted %lu scenes %lu rejoins %lu\n",
           (unsigned long)wire.received, (unsigned long long)wire.received_bytes, (unsigned long)wire.sent,
           (unsigned long long)wire.sent_bytes, (unsigned long)wire.bad, (unsigned long)wire.refused,
           (unsigned long)game.omitted_moved, (unsigned long)game.scene_changes, (unsigned long)game.rejoins);
}

static void report(FILE *out, uint64_t us)
{
    unsigned i;
    rpg_write_state(out, game.tick, &game.world, &game.game);
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i) {
        const P2eNetGameSlotCounters *c = &game.slots[i].count;
        fprintf(out, "slot %u accepted %lu duplicate %lu old %lu early %lu applied %lu repeated %lu neutral %lu"
                     " snapshots %lu\n",
                i, (unsigned long)c->accepted, (unsigned long)c->duplicate, (unsigned long)c->old,
                (unsigned long)c->early, (unsigned long)c->applied, (unsigned long)c->repeated,
                (unsigned long)c->neutral, (unsigned long)snapshots[i]);
    }
    fprintf(out, "snapshot bytes at most %lu moved at most %lu omitted %lu scenes %lu rejoins %lu\n",
            (unsigned long)largest_snapshot, (unsigned long)game.most_moved, (unsigned long)game.omitted_moved,
            (unsigned long)game.scene_changes, (unsigned long)game.rejoins);
    fprintf(out, "step us average %.1f worst %lu over %lu ticks\n",
            steps ? (double)step_total_us / steps : 0.0, (unsigned long)step_worst_us, (unsigned long)steps);
    times_write(out, &tick_times);
    fprintf(out, "\n");
    write_wire(out, &wire, &at_start, &at_finish, us);
    fprintf(out, "state bytes slot %lu + %lu, server %lu + %lu, arena %lu\n",
            (unsigned long)sizeof(P2eNetSlot), (unsigned long)sizeof(P2eNetGameSlot),
            (unsigned long)sizeof session, (unsigned long)sizeof game,
            (unsigned long)p2e_pak_world_memory(game.pak));
}

int main(int argc, char **argv)
{
    Options o;
    P2ePak pak;
    P2eNetPartyConfig config = {0};
    P2eUdpEndpoint local;
    P2eResult result;
    uint64_t now, start, next_step = 0, next_keepalive, finish = 0, stepped_from = 0, dropped_ticks = 0;
    uint64_t next_stats;
    uint32_t last_tick = 0;
    int started = 0;

    host_begin();
    if (!parse_options(&o, argc, argv, NETPLAY_RPG_SERVER)) {
        if (o.config_failed) return 1;
        fprintf(stderr, "usage: netplay_rpg_server --pak <GAME.PAK> | --config server.cfg [--address a.b.c.d] [--port n]\n"
                        "       [--port-file path] [--ticks n] [--loss percent] [--seed n] [--result path]\n"
                        "       [--join seconds] [--after-result ticks]\n");
        return NETPLAY_EXIT_USAGE;
    }
    if (!host_pak(&pak, o.pak)) return 1;
    config.pak = &pak;
    config.arena = host_arena();
    config.arena_size = P2E_ARENA_BYTES;
    config.guest_id = P2E_NETPARTY_TEMPLATE_GUEST;
    config.behaviours = p2e_behaviours;
    config.behaviour_count = p2e_behaviour_count;
    result = p2e_netparty_server_init(&game, &config);
    if (result != P2E_OK) {
        fprintf(stderr, "error: cannot start the game: %s\n", p2e_result_string(result));
        return 1;
    }
    if (game.unbound_scripts)
        fprintf(stderr, "warning: %lu scripts have no behaviour in this server and do nothing\n",
                (unsigned long)game.unbound_scripts);
    if (!p2e_net_server_init(&session, P2E_NET_PARTY_PLAYERS, p2e_netparty_fingerprint(&pak),
                             P2E_NETGAME_SIMULATION_HZ, P2E_NETGAME_SNAPSHOT_HZ)) return 1;
    session.idle_ms = P2E_NETPARTY_IDLE_MS;
    session.secret = host_secret();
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
    printf("listening on %u.%u.%u.%u:%u for 2 players\n", local.address[0], local.address[1], local.address[2],
           local.address[3], local.port);

    start = next_keepalive = host_us();
    last_tick = o.ticks;
    next_stats = start;
    for (;;) {
        unsigned ran = 0;
        now = host_us();
        receive(now);
        p2e_net_server_expire(&session, now / 1000u);
        sync_slots();
        if (!started) {
            if (established() == P2E_NET_PARTY_PLAYERS) {
                started = 1;
                stepped_from = next_step = now;
                at_start = wire;
            } else if (o.join && now - start >= (uint64_t)o.join * 1000000u) {
                fprintf(stderr, "error: only %u of 2 players joined\n", established());
                return 1;
            }
        }
        while (started && !finish && now >= next_step && ran++ < NETPLAY_CATCH_UP) {
            const uint32_t tick = game.tick;
            const uint64_t before = host_us();
            uint64_t took;
            result = p2e_netparty_server_step(&game);
            took = host_us() - before;
            next_step += NETPLAY_TICK_US;
            if (result != P2E_OK) {
                fprintf(stderr, "error: stopped at tick %lu: %s\n", (unsigned long)game.tick,
                        p2e_result_string(result));
                return 1;
            }
            if (game.tick == tick) continue; /* nobody seated */
            step_total_us += took;
            if (took > step_worst_us) step_worst_us = took;
            ++steps;
            progress();
            if (o.after_result && game.game.var[PLACE_VAR] == PLACE_ENDING &&
                (!last_tick || last_tick > game.tick + o.after_result))
                last_tick = game.tick + o.after_result;
            if (last_tick && game.tick == last_tick) {
                finish = now + LINGER_US;
                at_finish = wire;
                next_keepalive = now;
            } else if (p2e_netparty_server_snapshot_due(&game)) {
                publish(now);
                next_keepalive = now + KEEPALIVE_US;
            }
            times_add(&tick_times, host_us() - before);
            if (o.check && game.tick % o.check == 0) rpg_write_state(stdout, game.tick, &game.world, &game.game);
        }
        /* Too far behind to catch up: give the lost time up and count it. */
        if (started && !finish && now > next_step + NETPLAY_CATCH_UP * NETPLAY_TICK_US) {
            dropped_ticks += (now - next_step) / NETPLAY_TICK_US;
            next_step = now;
        }
        /* Before the start and after the end nothing steps: repeat the state
         * so idle clients stay and late ones get the final one. */
        if ((!started || finish) && now >= next_keepalive) {
            publish(now);
            next_keepalive = now + KEEPALIVE_US;
        }
        if (finish && now >= finish) break;
        if (o.stats && now >= next_stats) {
            counters(finish ? "finished" : started ? (established() ? "playing" : "paused") : "waiting");
            next_stats = now + (uint64_t)o.stats * 1000000u;
        }
        host_sleep();
    }

    report(stdout, finish - LINGER_US - stepped_from);
    printf("ticks given up %lu\n", (unsigned long)dropped_ticks);
    if (o.result) {
        FILE *out = fopen(o.result, "w");
        if (!out) {
            fprintf(stderr, "error: cannot write %s\n", o.result);
            return 1;
        }
        report(out, finish - LINGER_US - stepped_from);
        if (!close_output(out, o.result)) return 1;
    }
    p2e_udp_close(&wire.socket);
    return 0;
}
