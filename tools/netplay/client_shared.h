/* Shared scripted input, snapshot pump and port discovery for both clients. */
#ifndef P2E_NETPLAY_CLIENT_SHARED_H
#define P2E_NETPLAY_CLIENT_SHARED_H

#include "script.h"

static P2eNetClient session;
static P2eNetGameClient game;
static P2eWorld world;
static Wire wire;

/* The held state on the `frame`th tick this client sends. */
static P2eNetInputSample held_at(const Options *o, uint32_t frame)
{
    P2eNetInputSample held;
    memset(&held, 0, sizeof held);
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

#endif
