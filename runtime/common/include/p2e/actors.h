/* Optional fixed-step boundary for the authored player (2D or first person) and
 * the other bodies: one in 2D, up to three in first person. */
#ifndef P2E_ACTORS_H
#define P2E_ACTORS_H

#include "p2e/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_ACTOR_SLOTS 4u

typedef struct P2eActorCommand {
    uint32_t tick, slot;
    P2eInput input; /* held buttons and axes, never precomputed edges */
} P2eActorCommand;

typedef struct P2eActorSlot {
    uint64_t entity_id;
    uint32_t entity;
    P2eInput input;    /* last accepted input, initially all buttons held */
    uint32_t pressed;  /* new presses on the last accepted step */
} P2eActorSlot;

/* Caller-owned; it must outlive the world's use of it. Treat fields as
 * read-only after binding. Slot 0 uses world->player for compatibility with
 * scripts and the camera. Each other slot has its own state, collides with the
 * level and, if it falls out, respawns at its own start. It does not issue
 * sounds, fire triggers or drive player sprite animation. The bodies pass
 * through each other. */
typedef struct P2eActorSet {
    const P2eWorld *world;
    uint64_t scene_id;
    P2eActorSlot slots[P2E_ACTOR_SLOTS];
    P2ePlayerState others[P2E_ACTOR_SLOTS - 1u]; /* of slots 1 on */
    uint32_t tick; /* next command tick, starts at zero, wraps modulo 2^32 */
    uint32_t count; /* slots bound: 2 after p2e_actors_bind */
} P2eActorSet;

/* Bind once after each successful world_init, including same-scene restarts.
 * Use one set per world and do not interleave with p2e_world_update.
 * Both actors must be enabled roots. The second ID names a distinct 2D leaf
 * in this scene, bare or with a world sprite, without gameplay components.
 * A static collider cannot be detected here, because the cooker bakes it into
 * the level's triangles; the 2D controller does not collide with those.
 * A failed bind leaves both arguments unchanged. */
P2eResult p2e_actors_bind(P2eActorSet *actors, P2eWorld *world, uint64_t second_id);

/* Bind one more first-person body to the next slot, before the first step. The
 * ID names a second player as for p2e_actors_bind, not one already bound.
 * P2E_ERR_LIMIT when all P2E_ACTOR_SLOTS are taken, P2E_ERR_FORMAT for a 2D
 * scene or a body that will not do; a failure changes nothing. */
P2eResult p2e_actors_add(P2eActorSet *actors, P2eWorld *world, uint64_t id);

/* Advance by 1/60 s in slot order. Supply zero to `count` commands in any order
 * (NULL for zero). Absent slots release all inputs. Over capacity returns
 * P2E_ERR_LIMIT. Stale bindings, invalid ticks, slots, inputs or duplicates
 * return P2E_ERR_FORMAT. Errors never advance the tick or consume inputs.
 * Service saves and switch scenes after the step as for p2e_world_update. */
P2eResult p2e_actors_step(P2eActorSet *actors, P2eWorld *world, const P2eActorCommand *commands, uint32_t count);

/* One 1/60 s step of a first-person actor's own movement and collision, as
 * p2e_actors_step moves it, without sounds, triggers or scripts: what a client
 * runs to predict its player. `pressed` is what is newly held. A disabled actor
 * does not move. */
void p2e_actor_move(P2eWorld *world, uint32_t slot, const P2eInput *input, uint32_t pressed);

#ifdef __cplusplus
}
#endif
#endif
