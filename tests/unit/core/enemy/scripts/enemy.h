/* The M-033 enemy scene: its behaviour, the injected pad input and the result
 * line. The host test (tests/unit/core/test_collision.cpp) and the PS2 driver
 * (tests/emulator/enemy.c) include this one file, so both run the same game
 * with the same input and must print the line in ../expected.txt. */
#ifndef ENEMY_SCENE_H
#define ENEMY_SCENE_H

#include <math.h>
#include <stdio.h>

#include "p2e/game.h"

#define ENEMY_STEPS 600u
#define ENEMY_ENTITY 3u     /* in scenes/main.p2scene */
#define ENEMY_EYE 1.0f     /* above the enemy's centre */
#define ENEMY_CATCH 0.9f   /* units, over the floor */
#define ENEMY_PATIENCE 1.0f /* seconds unseen before it gives up the chase */
#define ENEMY_REPLAN 0.25f  /* seconds between path requests */

enum { ENEMY_PATROL, ENEMY_CHASE, ENEMY_SEARCH };

enum {
    ENEMY_SIGHTINGS, /* times it began a chase */
    ENEMY_LOSSES,    /* times it gave one up */
    ENEMY_CAUGHT,
    ENEMY_ROUND_CM,  /* x where it last came round to the player's side */
    ENEMY_CAUGHT_X,  /* where it was on the last catch, centimetres */
    ENEMY_CAUGHT_Z,
    ENEMY_PATHS,     /* searches that found a way */
    ENEMY_FAILURES   /* searches or requests that did not */
};

/* Its state: i[0] mode, i[1] post entity, f[2..4] where the player was last
 * seen, f[5] time unseen, f[6] time to the next request, i[7] the request is
 * unanswered, f[8] last z. */
static inline void enemy_count(P2eWorld *w, uint32_t var) { p2e_set_var(w, var, p2e_var(w, var) + 1); }

static inline void enemy_start(P2eWorld *w, P2eScript *self)
{
    self->state.i[1] = (int32_t)p2e_find(w, p2e_hash("post"), P2E_NONE);
    self->state.f[8] = p2e_position(w, self->entity)[2];
}

/* A clear line from the enemy's eye to the player's, within `range`. */
static inline int enemy_sees(const P2eWorld *w, const float eye[3], const float target[3], float range)
{
    const P2eQueryFilter all = {P2E_QUERY_ALL, -1.0f};
    const float x = target[0] - eye[0], y = target[1] - eye[1], z = target[2] - eye[2];
    P2eQueryHit hit;
    return x * x + y * y + z * z <= range * range && p2e_query_segment(w, eye, target, all, &hit) == P2E_QUERY_MISS;
}

/* param[0]: speed, param[1]: how far it sees. */
static inline void enemy_update(P2eWorld *w, P2eScript *self, float dt)
{
    int32_t *mode = &self->state.i[0];
    float *last = &self->state.f[2];
    float *at = p2e_position(w, self->entity);
    const float *player = p2e_position(w, p2e_player(w));
    const float eye[3] = {at[0], at[1] + ENEMY_EYE, at[2]};
    const float dx = player[0] - at[0], dz = player[2] - at[2];
    const int sees = enemy_sees(w, eye, player, self->param[1]);
    const float *goal;
    float post[3];
    P2ePathStatus status;
    int k;

    if (sees && dx * dx + dz * dz < ENEMY_CATCH * ENEMY_CATCH) {
        enemy_count(w, ENEMY_CAUGHT);
        p2e_set_var(w, ENEMY_CAUGHT_X, (int32_t)(at[0] * 100.0f));
        p2e_set_var(w, ENEMY_CAUGHT_Z, (int32_t)(at[2] * 100.0f));
        p2e_hurt_player(w);
        p2e_activate(w, self->entity); /* both start again; this drops the path */
        return;
    }
    if (sees) {
        if (*mode != ENEMY_CHASE) {
            enemy_count(w, ENEMY_SIGHTINGS);
            *mode = ENEMY_CHASE;
            self->state.f[6] = 0.0f;
        }
        for (k = 0; k < 3; k++) last[k] = player[k];
        self->state.f[5] = 0.0f;
    } else if (*mode == ENEMY_CHASE) {
        self->state.f[5] += dt;
        if (self->state.f[5] > ENEMY_PATIENCE) {
            enemy_count(w, ENEMY_LOSSES);
            *mode = ENEMY_SEARCH; /* go and look where they were */
        }
    }
    if (*mode == ENEMY_SEARCH) {
        const float x = last[0] - at[0], z = last[2] - at[2];
        if (x * x + z * z < 0.25f) {
            *mode = ENEMY_PATROL;
            self->state.f[6] = 0.0f;
        }
    }
    p2e_world_position(w, (uint32_t)self->state.i[1], post);
    if (*mode == ENEMY_PATROL) {
        const float x = post[0] - at[0], z = post[2] - at[2];
        if (x * x + z * z < 0.25f) {
            uint32_t next = p2e_find(w, p2e_hash("post"), (uint32_t)self->state.i[1]);
            if (next == P2E_NONE) next = p2e_find(w, p2e_hash("post"), P2E_NONE);
            self->state.i[1] = (int32_t)next;
            p2e_world_position(w, next, post);
            self->state.f[6] = 0.0f;
        }
    }
    goal = *mode == ENEMY_PATROL ? post : last;

    /* Count each answer once, then ask again a little later. The earlier path
     * is followed in the meantime. */
    status = p2e_path_status(w, self->entity);
    if (self->state.i[7] && status != P2E_PATH_PENDING) {
        self->state.i[7] = 0;
        enemy_count(w, status == P2E_PATH_READY ? ENEMY_PATHS : ENEMY_FAILURES);
    }
    self->state.f[6] -= dt;
    if (self->state.f[6] <= 0.0f && status != P2E_PATH_PENDING) {
        if (p2e_path_request(w, self->entity, at, goal) == P2E_PATH_PENDING) self->state.i[7] = 1;
        else enemy_count(w, ENEMY_FAILURES);
        self->state.f[6] = ENEMY_REPLAN;
    }
    p2e_path_follow(w, self->entity, self->param[0], dt);
    if (self->state.f[8] < 0.0f && at[2] >= 0.0f) p2e_set_var(w, ENEMY_ROUND_CM, (int32_t)(at[0] * 100.0f));
    self->state.f[8] = at[2];
}

#define ENEMY_BEHAVIOURS {"enemy", enemy_start, enemy_update, NULL, NULL, NULL}

/* The pad at each fixed step. The player waits behind the wall, is seen when
 * the enemy walks out past its end, then slips east along it (walking is 1/15
 * of a metre a step) and waits again. */
static inline P2eInput enemy_input(uint32_t step)
{
    P2eInput in = {0, 0.0f, 0.0f, 0.0f, 0.0f};
    if (step >= 150 && step < 255) in.left_x = 1.0f;
    return in;
}

/* What the drivers watch: the step of the first catch. */
typedef struct EnemyRun {
    uint32_t caught_at;
} EnemyRun;

static inline void enemy_watch(const P2eWorld *w, uint32_t step, EnemyRun *run)
{
    if (!run->caught_at && p2e_var(w, ENEMY_CAUGHT)) run->caught_at = step;
}

static inline void enemy_report(P2eWorld *w, const EnemyRun *run, char *out, size_t size)
{
    float enemy[3];
    p2e_world_position(w, ENEMY_ENTITY, enemy);
    snprintf(out, size,
             "sightings=%d losses=%d caught=%d catch_step=%u catch_at=%d,%d round=%d paths=%d failures=%d enemy=%d,%d",
             (int)p2e_var(w, ENEMY_SIGHTINGS), (int)p2e_var(w, ENEMY_LOSSES), (int)p2e_var(w, ENEMY_CAUGHT),
             (unsigned)run->caught_at, (int)p2e_var(w, ENEMY_CAUGHT_X), (int)p2e_var(w, ENEMY_CAUGHT_Z),
             (int)p2e_var(w, ENEMY_ROUND_CM), (int)p2e_var(w, ENEMY_PATHS), (int)p2e_var(w, ENEMY_FAILURES),
             (int)(enemy[0] * 100.0f), (int)(enemy[2] * 100.0f));
}

#endif
