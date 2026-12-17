/* Shared by the arena server, the arena clients and the loopback test: a
 * scripted player that hunts, and the state lines that must agree. It knows the
 * arena script's variables (samples/arena/scripts/arena.c). */
#ifndef P2E_NETPLAY_ARENA_TOOL_H
#define P2E_NETPLAY_ARENA_TOOL_H

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "p2e/netarena.h"

/* Variables of side 0 and side 1. */
static const int kArenaHealthVar[2] = {4, 17}, kArenaAmmoVar[2] = {5, 18}, kArenaWeaponVar[2] = {6, 19};
#define ARENA_WINNER_VAR 7

/* --- State ----------------------------------------------------------------- */

/* Every replicated entity as the wire carries it, so that a server and a client
 * that agree give one number. */
static inline uint64_t arena_entity_hash(const P2eWorld *w, const uint8_t *replicated, unsigned *enabled)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    uint32_t i;
    unsigned k, count = 0;
    for (i = 0; i < p2e_entity_count(w); ++i) {
        const P2eEntity *e = &w->entities[i];
        int16_t fields[8];
        if (!((replicated[i / 8u] >> (i % 8u)) & 1)) continue;
        fields[0] = (int16_t)(e->flags & P2E_ENTITY_ENABLED);
        for (k = 0; k < 3; ++k) fields[1 + k] = p2e_netarena_coarse(e->position[k]);
        for (k = 0; k < 4; ++k) fields[4 + k] = p2e_netarena_unit(e->rotation[k]);
        count += (unsigned)fields[0];
        for (k = 0; k < sizeof fields; ++k) hash = (hash ^ ((const uint8_t *)fields)[k]) * UINT64_C(1099511628211);
    }
    if (enabled) *enabled = count;
    return hash;
}

/* The two actors, the variables a client is sent and the other 3D entities. */
static inline void arena_write_state(FILE *out, uint32_t tick, const P2eWorld *w, const int32_t *var,
                                     const uint32_t actors[2], const P2ePlayerState *states[2],
                                     const uint8_t *replicated)
{
    unsigned i, enabled = 0;
    const uint64_t hash = arena_entity_hash(w, replicated, &enabled);
    fprintf(out, "final tick %lu\n", (unsigned long)tick);
    for (i = 0; i < 2; ++i) {
        const float *at = w->entities[actors[i]].position;
        fprintf(out, "actor %u x %ld y %ld z %ld yaw %d pitch %d\n", i, (long)p2e_netarena_fine(at[0]),
                (long)p2e_netarena_fine(at[1]), (long)p2e_netarena_fine(at[2]),
                p2e_netarena_angle(states[i]->yaw), p2e_netarena_angle(states[i]->pitch));
    }
    fprintf(out, "vars");
    for (i = 0; i < P2E_NET_WORLD_VARS; ++i) fprintf(out, " %ld", (long)var[i]);
    fprintf(out, "\nentities enabled %u hash %08lx%08lx\n", enabled, (unsigned long)(hash >> 32),
            (unsigned long)(hash & 0xffffffffu));
}

static inline void arena_write_client(FILE *out, const P2eNetArenaClient *client, const P2eWorld *w)
{
    const uint32_t actors[2] = {client->actors.slots[0].entity, client->actors.slots[1].entity};
    const P2ePlayerState *states[2] = {&w->player, &client->actors.others[0]};
    arena_write_state(out, client->link.next_tick, w, client->game.var, actors, states, client->replicated);
}

static inline void arena_write_server(FILE *out, const P2eNetArenaServer *server)
{
    const uint32_t actors[2] = {p2e_player(&server->world), server->guest};
    const P2ePlayerState none = server->actors.others[0];
    const P2ePlayerState *states[2] = {&server->world.player, &none};
    arena_write_state(out, server->tick, &server->world, server->game.var, actors, states, server->replicated);
}

/* --- A scripted player ----------------------------------------------------- */

/* Zero-initialize. */
typedef struct ArenaHunt {
    uint32_t ticks, stuck, detour;
    float last[2];
    uint16_t buttons; /* of the last tick, to press and release */
} ArenaHunt;

static inline int16_t arena_hunt_axis(float value)
{
    const float scaled = value * 32767.0f;
    return (int16_t)(scaled > 32767.0f ? 32767.0f : scaled < -32767.0f ? -32767.0f : scaled);
}

static inline int arena_sees(const P2eWorld *w, const float eye[3], const float at[3])
{
    const P2eQueryFilter all = {P2E_QUERY_ALL, -1.0f};
    P2eQueryHit hit;
    return p2e_query_segment(w, eye, at, all, &hit) == P2E_QUERY_MISS;
}

/* One tick of held input from what the client's world shows: it shoots the
 * other player on sight, else a drone, else walks around the cover towards the
 * other player. `side` is the client's own. */
static inline P2eNetInputSample arena_hunt(P2eWorld *w, unsigned side, ArenaHunt *h)
{
    /* The view is some ticks old, so turn gently: by the error over this many
     * ticks of full turn. */
    const float turn = 2.4f / 60.0f * 10.0f;
    P2eNetInputSample held;
    float eye[3], dir[3], goal[3], aim[3] = {0, 0, 0};
    const unsigned other = side ^ 1u;
    const int two = p2e_var(w, 28) != 0;
    const float *rival = NULL;
    uint32_t drone = P2E_NONE;
    int shooting = 0, k;
    float nearest = 1e9f, yaw, flat;

    memset(&held, 0, sizeof held);
    ++h->ticks;
    if (p2e_var(w, ARENA_WINNER_VAR) || p2e_var(w, (uint32_t)kArenaHealthVar[side]) <= 0 ||
        !p2e_actor_aim(w, side, eye, dir)) {
        h->buttons = 0;
        return held;
    }
    if (two && p2e_var(w, (uint32_t)kArenaHealthVar[other]) > 0)
        rival = w->entities[p2e_actor_entity(w, other)].position;
    if (rival && arena_sees(w, eye, rival)) {
        for (k = 0; k < 3; ++k) aim[k] = rival[k];
        shooting = 1;
    }
    while ((drone = p2e_find(w, p2e_hash("arena-bot"), drone)) != P2E_NONE) {
        const float *at = w->entities[drone].position;
        const float d = (at[0] - eye[0]) * (at[0] - eye[0]) + (at[2] - eye[2]) * (at[2] - eye[2]);
        if (shooting || !p2e_enabled(w, drone) || d >= nearest || d > 100.0f || !arena_sees(w, eye, at)) continue;
        nearest = d;
        for (k = 0; k < 3; ++k) aim[k] = at[k];
    }
    if (nearest < 1e9f) shooting = 1;

    if (shooting) {
        for (k = 0; k < 3; ++k) goal[k] = aim[k];
    } else if (rival) {
        for (k = 0; k < 3; ++k) goal[k] = rival[k];
        /* Round the separator by the side already nearer. */
        if (goal[2] * eye[2] < 0.0f && fabsf(eye[0]) < 3.6f) {
            goal[0] = (eye[0] > 0.0f || (eye[0] == 0.0f && !side)) ? 4.3f : -4.3f;
            goal[2] = eye[2] * 0.3f;
        }
    } else {
        goal[0] = side ? -4.3f : 4.3f;
        goal[1] = eye[1];
        goal[2] = 0.0f;
    }

    yaw = atan2f(dir[0] * (goal[2] - eye[2]) - dir[2] * (goal[0] - eye[0]),
                 dir[0] * (goal[0] - eye[0]) + dir[2] * (goal[2] - eye[2]));
    flat = sqrtf((goal[0] - eye[0]) * (goal[0] - eye[0]) + (goal[2] - eye[2]) * (goal[2] - eye[2]));
    held.right_x = arena_hunt_axis(yaw / turn);
    if (shooting) {
        const float pitch = atan2f(goal[1] - eye[1], flat) - asinf(dir[1]);
        held.right_y = arena_hunt_axis(-pitch / (turn * 0.7f));
        if (fabsf(yaw) < 0.07f && fabsf(pitch) < 0.06f) held.buttons |= P2E_PAD_R1;
        held.left_x = arena_hunt_axis((h->ticks / 50u + side) % 2u ? 0.45f : -0.45f);
        if (flat > 6.0f) held.left_y = -32767;
    } else {
        held.right_y = arena_hunt_axis(asinf(dir[1]) / (turn * 0.7f));
        if (fabsf(yaw) < 0.6f) held.left_y = -32767;
        /* Stuck against something: sidestep and jump for a while. */
        if (h->ticks % 30u == 0) {
            if (fabsf(eye[0] - h->last[0]) + fabsf(eye[2] - h->last[1]) < 0.15f) h->detour = 30;
            h->last[0] = eye[0];
            h->last[1] = eye[2];
        }
        if (h->detour) {
            --h->detour;
            held.left_x = side ? -32767 : 32767;
            if (h->detour == 20) held.buttons |= P2E_PAD_CROSS;
        }
    }
    /* The launcher while it has charges, now and then. */
    if ((p2e_var(w, (uint32_t)kArenaWeaponVar[side]) != 0) !=
            (p2e_var(w, (uint32_t)kArenaAmmoVar[side]) > 4) &&
        h->ticks % 40u == 0)
        held.buttons |= P2E_PAD_L1;
    h->buttons = held.buttons;
    return held;
}

#endif
