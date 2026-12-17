/* Dedicated server of the arena (contract C14), built with the arena template's
 * script. It alone runs the rules; one to four people join, drones take the other
 * sides.
 *
 *   netplay_arena_server --pak GAME.PAK [--actor <player 2's ID, hex> [...3, ...4]]
 *     [--address 127.0.0.1] [--port 47800, 0 = any] [--port-file <path>]
 *     [--players 1..4] [--ticks N, 0 = no limit] [--loss percent] [--seed S]
 *     [--result <path>] [--join seconds, 30, 0 = for ever] [--after-result N]
 *
 * It starts simulating once that many players are established. At the tick
 * limit, or N ticks after a winner with --after-result, it repeats the final
 * snapshot for a second, prints and exits. */
#include "host.h"

#include "arena_tool.h"
#include "p2e/netarena.h"

#define KEEPALIVE_US (1000000u / P2E_NETGAME_SNAPSHOT_HZ)
#define LINGER_US 1000000u

static P2eNetServer session;
static P2eNetArenaServer game;
static Wire wire, at_start, at_finish;
static uint64_t step_total_us, step_worst_us;
static Times tick_times; /* a step and, when due, its snapshot */
static uint32_t steps, largest_snapshot;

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
            p2e_netarena_server_input(&game, slot, &input, &session.slots[slot].input_ack);
        }
    }
}

/* One line of counters, for a run that is watched or stopped from outside. */
static void counters(void)
{
    printf("stats tick %lu seated %u ", (unsigned long)game.tick, established());
    times_write(stdout, &tick_times);
    printf(" received %lu bytes %llu sent %lu bytes %llu bad %lu refused %lu omitted %lu restarts %lu\n",
           (unsigned long)wire.received, (unsigned long long)wire.received_bytes, (unsigned long)wire.sent,
           (unsigned long long)wire.sent_bytes, (unsigned long)wire.bad, (unsigned long)wire.refused,
           (unsigned long)game.omitted_entities, (unsigned long)game.scene_changes);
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

int main(int argc, char **argv)
{
    Options o;
    P2ePak pak;
    P2eNetArenaConfig config = {0};
    P2eUdpEndpoint local;
    P2eResult result;
    uint64_t now, start, next_step = 0, next_keepalive, finish = 0, stepped_from = 0, dropped_ticks = 0;
    uint64_t next_stats;
    uint32_t last_tick = 0;
    int started = 0;

    host_begin();
    if (!parse_options(&o, argc, argv, NETPLAY_ARENA_SERVER)) {
        fprintf(stderr, "usage: netplay_arena_server --pak <GAME.PAK> [--actor <hex id>] [--address a.b.c.d]\n"
                        "       [--port n] [--port-file path] [--players 1..4] [--ticks n] [--loss percent]\n"
                        "       [--seed n] [--result path] [--join seconds] [--after-result ticks]\n");
        return NETPLAY_EXIT_USAGE;
    }
    if (!host_pak(&pak, o.pak)) return 1;
    config.pak = &pak;
    config.arena = host_arena();
    config.arena_size = P2E_ARENA_BYTES;
    config.guest_id = o.actors[0];
    config.more_ids[0] = o.actor_count > 1 ? o.actors[1] : P2E_NETARENA_TEMPLATE_THIRD;
    config.more_ids[1] = o.actor_count > 2 ? o.actors[2] : P2E_NETARENA_TEMPLATE_FOURTH;
    config.behaviours = p2e_behaviours;
    config.behaviour_count = p2e_behaviour_count;
    config.players = o.players;
    result = p2e_netarena_server_init(&game, &config);
    if (result != P2E_OK) {
        fprintf(stderr, "error: cannot start the scene: %s\n", p2e_result_string(result));
        return 1;
    }
    if (game.unbound_scripts)
        fprintf(stderr, "warning: %lu scripts have no behaviour in this server and do nothing\n",
                (unsigned long)game.unbound_scripts);
    if (!p2e_net_server_init(&session, o.players, p2e_netarena_fingerprint(&pak),
                             P2E_NETGAME_SIMULATION_HZ, P2E_NETGAME_SNAPSHOT_HZ)) return 1;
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
    printf("listening on %u.%u.%u.%u:%u for %lu players\n", local.address[0], local.address[1], local.address[2],
           local.address[3], local.port, (unsigned long)o.players);

    last_tick = o.ticks;
    start = next_keepalive = host_us();
    next_stats = start;
    for (;;) {
        unsigned ran = 0;
        now = host_us();
        receive(now);
        p2e_net_server_expire(&session, now / 1000u);
        sync_slots();
        if (!started) {
            if (established() >= o.players) {
                started = 1;
                stepped_from = next_step = now;
                at_start = wire;
            } else if (o.join && now - start >= (uint64_t)o.join * 1000000u) {
                fprintf(stderr, "error: only %u of %lu players joined\n", established(), (unsigned long)o.players);
                return 1;
            }
        }
        while (started && !finish && now >= next_step && ran++ < NETPLAY_CATCH_UP) {
            const uint64_t before = host_us();
            uint64_t took;
            result = p2e_netarena_server_step(&game);
            took = host_us() - before;
            step_total_us += took;
            if (took > step_worst_us) step_worst_us = took;
            ++steps;
            if (result != P2E_OK) {
                fprintf(stderr, "error: stopped at tick %lu: %s\n", (unsigned long)game.tick,
                        p2e_result_string(result));
                return 1;
            }
            next_step += NETPLAY_TICK_US;
            if (o.after_result && game.game.var[ARENA_WINNER_VAR] &&
                (!last_tick || last_tick > game.tick + o.after_result))
                last_tick = game.tick + o.after_result;
            if (last_tick && game.tick == last_tick) {
                finish = now + LINGER_US;
                at_finish = wire;
                next_keepalive = now;
            } else if (p2e_netarena_server_snapshot_due(&game)) {
                publish(now);
            }
            times_add(&tick_times, host_us() - before);
            if (o.check && game.tick % o.check == 0) arena_write_server(stdout, &game);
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
            counters();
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
