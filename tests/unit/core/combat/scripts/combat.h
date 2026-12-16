/* The M-032 scripted combat scene: behaviours, the injected pad input and the
 * result line. The host test (tests/unit/core/test_collision.cpp) and the PS2
 * driver (tests/emulator/combat.c) include this one file, so both run the same
 * game with the same input and must print the line in ../expected.txt. */
#ifndef COMBAT_SCENE_H
#define COMBAT_SCENE_H

#include <stdio.h>

#include "p2e/game.h"

#define COMBAT_STEPS 280u
#define COMBAT_DAMAGE 40u
#define COMBAT_REACH 50.0f
#define COMBAT_LOG 8 /* shots remembered */

enum {
    COMBAT_AMMO,
    COMBAT_SHOTS,
    COMBAT_HITS,
    COMBAT_WALLS,
    COMBAT_DRY,
    COMBAT_PICKUPS,
    COMBAT_REMOVED, /* health the damaged events reported */
    COMBAT_KILLS,
    COMBAT_SPAWNS,
    COMBAT_TARGET = 16, /* per shot: entity hit, or -1 for geometry */
    COMBAT_CM = 32      /* per shot: distance in centimetres */
};

static inline void combat_add(P2eWorld *w, uint32_t var, int32_t n) { p2e_set_var(w, var, p2e_var(w, var) + n); }

/* On the player: R1 fires, L1 brings a dead target back. */
static inline void combat_gun_start(P2eWorld *w, P2eScript *self) { p2e_set_var(w, COMBAT_AMMO, (int32_t)self->param[0]); }

static inline void combat_gun_update(P2eWorld *w, P2eScript *self, float dt)
{
    const uint32_t pressed = p2e_pressed(w);
    float eye[3], look[3];
    P2eShot shot;
    int32_t n;
    (void)dt;
    if ((pressed & P2E_PAD_L1) && p2e_spawn(w, p2e_hash("target")) != P2E_NONE) combat_add(w, COMBAT_SPAWNS, 1);
    if (!(pressed & P2E_PAD_R1)) return;
    if (p2e_var(w, COMBAT_AMMO) <= 0) {
        combat_add(w, COMBAT_DRY, 1);
        return;
    }
    if (!p2e_aim(w, eye, look)) return;
    combat_add(w, COMBAT_AMMO, -1);
    n = p2e_var(w, COMBAT_SHOTS);
    combat_add(w, COMBAT_SHOTS, 1);
    if (p2e_hitscan(w, eye, look, COMBAT_REACH, self->entity, &shot) != P2E_QUERY_HIT) return;
    if (n < COMBAT_LOG) {
        p2e_set_var(w, COMBAT_TARGET + (uint32_t)n, shot.target == P2E_NONE ? -1 : (int32_t)shot.target);
        p2e_set_var(w, COMBAT_CM + (uint32_t)n, (int32_t)(shot.fraction * COMBAT_REACH * 100.0f + 0.5f));
    }
    if (shot.target == P2E_NONE) {
        combat_add(w, COMBAT_WALLS, 1);
        return;
    }
    combat_add(w, COMBAT_HITS, 1);
    p2e_damage(w, shot.target, COMBAT_DAMAGE);
}

static inline void combat_target_start(P2eWorld *w, P2eScript *self) { p2e_set_health(w, self->entity, (uint32_t)self->param[0]); }

static inline void combat_target_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == P2E_EVENT_DAMAGED) combat_add(w, COMBAT_REMOVED, e->value);
    if (e->name == P2E_EVENT_DIED) {
        combat_add(w, COMBAT_KILLS, 1);
        p2e_despawn(w, self->entity);
    }
}

static inline void combat_ammo_contact(P2eWorld *w, P2eScript *self, int entered)
{
    if (!entered) return;
    combat_add(w, COMBAT_AMMO, (int32_t)self->param[0]);
    combat_add(w, COMBAT_PICKUPS, 1);
    p2e_despawn(w, self->entity);
}

#define COMBAT_BEHAVIOURS                                                        \
    {"gun", combat_gun_start, combat_gun_update, NULL, NULL, NULL},              \
    {"target", combat_target_start, NULL, NULL, combat_target_event, NULL},      \
    {"ammo", NULL, NULL, combat_ammo_contact, NULL, NULL}

/* The pad at each fixed step. Turning is 0.04 radians a step, looking up or
 * down 0.028, walking 1/15 of a metre. */
static inline P2eInput combat_input(uint32_t step)
{
    P2eInput in = {0, 0.0f, 0.0f, 0.0f, 0.0f};
    /* Two shots at the near target, then a click on an empty gun. */
    if (step == 30 || step == 35 || step == 40) in.buttons = P2E_PAD_R1;
    /* Sidestep onto the ammunition and back. */
    if (step >= 50 && step < 80) in.left_x = 1.0f;
    if (step >= 90 && step < 120) in.left_x = -1.0f;
    /* Kill it, then shoot the wall behind where it stood. */
    if (step == 130 || step == 140) in.buttons = P2E_PAD_R1;
    /* Right and down to the moving box. */
    if (step >= 150 && step < 165) in.right_x = 1.0f;
    if (step >= 150 && step < 154) in.right_y = 1.0f;
    if (step == 170) in.buttons = P2E_PAD_R1;
    /* Left, to the target behind the wall; then the gun is empty again. */
    if (step >= 180 && step < 184) in.right_y = -1.0f;
    if (step >= 180 && step < 210) in.right_x = -1.0f;
    if (step == 220 || step == 230) in.buttons = P2E_PAD_R1;
    /* Bring the dead target back. */
    if (step == 240) in.buttons = P2E_PAD_L1;
    return in;
}

static inline void combat_report(const P2eWorld *w, char *out, size_t size)
{
    uint32_t e = P2E_NONE, hp[3] = {0, 0, 0};
    int alive[3] = {0, 0, 0}, i, shots = (int)p2e_var(w, COMBAT_SHOTS);
    size_t at;
    for (i = 0; i < 3; i++) {
        e = p2e_find(w, p2e_hash("target"), e);
        if (e == P2E_NONE) break;
        hp[i] = p2e_health(w, e);
        alive[i] = p2e_enabled(w, e);
    }
    at = (size_t)snprintf(out, size,
                          "shots=%d hits=%d walls=%d dry=%d ammo=%d pickups=%d removed=%d kills=%d spawns=%d "
                          "hp=%u,%u,%u enabled=%d%d%d log=",
                          shots, (int)p2e_var(w, COMBAT_HITS), (int)p2e_var(w, COMBAT_WALLS), (int)p2e_var(w, COMBAT_DRY),
                          (int)p2e_var(w, COMBAT_AMMO), (int)p2e_var(w, COMBAT_PICKUPS), (int)p2e_var(w, COMBAT_REMOVED),
                          (int)p2e_var(w, COMBAT_KILLS), (int)p2e_var(w, COMBAT_SPAWNS), (unsigned)hp[0], (unsigned)hp[1],
                          (unsigned)hp[2], alive[0], alive[1], alive[2]);
    for (i = 0; i < shots && i < COMBAT_LOG && at < size; i++)
        at += (size_t)snprintf(out + at, size - at, "%s%d:%d", i ? "," : "", (int)p2e_var(w, COMBAT_TARGET + (uint32_t)i),
                               (int)p2e_var(w, COMBAT_CM + (uint32_t)i));
}

#endif
