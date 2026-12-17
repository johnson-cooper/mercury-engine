/* A player for the racing template, shared by the host test (play.cpp) and the
 * PCSX2 check (tests/emulator/racing.c). It only presses pad buttons and moves
 * the left stick, choosing from what the game shows: where its car is, the track
 * points and the other cars. TIDY steers with the stick, brakes for turns at the
 * last moment and drives round slower cars; ORDINARY does the same with the
 * D-pad and more in hand; CARELESS holds the accelerator and steers late. */
#ifndef RACING_REPLAY_H
#define RACING_REPLAY_H

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "p2e/game.h"

/* Variables and states of samples/racing/scripts/racing.c. */
enum { RK_V_BEST = 2, RK_V_LAPS = 5, RK_V_STATE = 19 };
enum { RK_MENU, RK_COUNTDOWN, RK_RACE, RK_RESULTS };
enum { RK_TIDY, RK_CARELESS, RK_ORDINARY };

#define RK_CARS 4
#define RK_LAPS 3
#define RK_POINTS 128
#define RK_TIMEOUT (60 * 420) /* steps */

typedef struct RacingReplay {
    int style;
    uint32_t step, since; /* steps in all, and in the state now seen */
    int state, near, points;
    float point[RK_POINTS][2];
    uint32_t car[RK_CARS];
    uint32_t lap[RK_CARS][RK_LAPS], finish[RK_CARS], place[RK_CARS], laps[RK_CARS];
    uint32_t place_at_finish; /* of the pad's car, when its race ended */
    int results_seen, done, failed;
    uint32_t hash;    /* of every car's position in every step */
    const char *shot; /* a picture to take after this step, or NULL */
    int knocks;       /* steps in which the pad's car lost much speed */
    float speed;
} RacingReplay;

static inline void racing_replay_init(RacingReplay *r, int style)
{
    memset(r, 0, sizeof *r);
    r->style = style;
    r->state = -1;
    r->hash = 2166136261u;
}

static inline void racing_find(RacingReplay *r, const P2eWorld *w)
{
    static const char *const tags[RK_CARS] = {"car0", "car1", "car2", "car3"};
    uint32_t e = P2E_NONE;
    int i;
    for (i = 0; i < RK_CARS; i++) r->car[i] = p2e_find(w, p2e_hash(tags[i]), P2E_NONE);
    r->points = 0;
    while (r->points < RK_POINTS && (e = p2e_find(w, p2e_hash("track-point"), e)) != P2E_NONE) {
        float at[3];
        p2e_world_position(w, e, at);
        r->point[r->points][0] = at[0];
        r->point[r->points][1] = at[2];
        r->points++;
    }
}

/* What the game has done since the last step. */
static inline void racing_watch(RacingReplay *r, const P2eWorld *w)
{
    int i, k;
    for (i = 0; i < RK_CARS; i++) {
        const P2eVehicleState *s = p2e_vehicle(w, r->car[i]);
        const uint8_t *bytes;
        if (!s) {
            r->failed = 1;
            return;
        }
        bytes = (const uint8_t *)s->position;
        for (k = 0; k < (int)sizeof s->position; k++) r->hash = (r->hash ^ bytes[k]) * 16777619u;
        if (s->lap > r->laps[i] && s->lap <= RK_LAPS) {
            r->lap[i][s->lap - 1u] = s->last_lap_steps;
            r->laps[i] = s->lap;
        }
        r->finish[i] = s->finish_steps;
        r->place[i] = s->place;
    }
}

static inline float racing_wrap(float a)
{
    while (a > 3.14159265f) a -= 6.28318531f;
    while (a < -3.14159265f) a += 6.28318531f;
    return a;
}

static inline void racing_drive(RacingReplay *r, const P2eWorld *w, P2eInput *in)
{
    const P2eVehicleState *s = p2e_vehicle(w, r->car[0]);
    const int careful = r->style != RK_CARELESS, ordinary = r->style == RK_ORDINARY;
    const float x = s->position[0], z = s->position[2];
    const float fx = -sinf(s->yaw), fz = -cosf(s->yaw);
    const float speed = s->velocity[0] * fx + s->velocity[2] * fz;
    float best = 1e30f, along = 0.0f, ahead, aim[2], shift = 0.0f, error, target = 30.0f, walked;
    int i, k, n = r->points, at;

    if (fabsf(r->speed) - fabsf(speed) > 2.0f) r->knocks++;
    r->speed = speed;

    /* The nearest leg, looked for around the last one. */
    at = r->near;
    for (k = -3; k <= 6; k++) {
        const int a = (r->near + k + n) % n, b = (a + 1) % n;
        const float dx = r->point[b][0] - r->point[a][0], dz = r->point[b][1] - r->point[a][1];
        const float l2 = dx * dx + dz * dz;
        float t = ((x - r->point[a][0]) * dx + (z - r->point[a][1]) * dz) / l2;
        float px, pz, d;
        t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        px = r->point[a][0] + dx * t - x;
        pz = r->point[a][1] + dz * t - z;
        d = px * px + pz * pz;
        if (d < best) {
            best = d;
            at = a;
            along = t * sqrtf(l2);
        }
    }
    r->near = at;

    /* The place to steer for. */
    ahead = along + (careful ? 6.0f + 0.3f * fabsf(speed) : 7.0f);
    i = at;
    for (;;) {
        const int b = (i + 1) % n;
        const float dx = r->point[b][0] - r->point[i][0], dz = r->point[b][1] - r->point[i][1];
        const float l = sqrtf(dx * dx + dz * dz);
        if (ahead <= l || l <= 0.0f) {
            const float t = l > 0.0f ? ahead / l : 0.0f;
            aim[0] = r->point[i][0] + dx * t;
            aim[1] = r->point[i][1] + dz * t;
            break;
        }
        ahead -= l;
        i = b;
    }

    if (careful) { /* round a car that is in the way */
        for (k = 1; k < RK_CARS; k++) {
            const P2eVehicleState *o = p2e_vehicle(w, r->car[k]);
            const float ox = o->position[0] - x, oz = o->position[2] - z;
            const float front = ox * fx + oz * fz, side = ox * -fz + oz * fx;
            if (front > 0.0f && front < 11.0f && fabsf(side) < 2.6f) shift = side >= 0.0f ? -3.4f : 3.4f;
        }
        aim[0] += -fz * shift;
        aim[1] += fx * shift;
        /* The speed from which every turn in sight can still be made. */
        walked = -along;
        for (k = 0; k < 14; k++) {
            const int a = (at + k) % n, b = (at + k + 1) % n, c = (at + k + 2) % n;
            const float ux = r->point[b][0] - r->point[a][0], uz = r->point[b][1] - r->point[a][1];
            const float vx = r->point[c][0] - r->point[b][0], vz = r->point[c][1] - r->point[b][1];
            const float in_length = sqrtf(ux * ux + uz * uz), out_length = sqrtf(vx * vx + vz * vz);
            const float turn = fabsf(atan2f(ux * vz - uz * vx, ux * vx + uz * vz));
            walked += in_length;
            if (turn >= 0.05f) {
                /* v / radius = the steering rate left at speed v (125 deg/s,
                 * half of it at 30 m/s), with a little in hand. */
                const float reach = (in_length < out_length ? in_length : out_length) / turn * 2.18f;
                const float corner = (ordinary ? 0.82f : 0.94f) * reach / (1.0f + reach * 0.5f / 30.0f);
                const float room = walked > 2.0f ? walked - 2.0f : 0.0f;
                const float allowed = sqrtf(corner * corner + 2.0f * 30.0f * (ordinary ? 0.45f : 0.6f) * room);
                if (allowed < target) target = allowed;
            }
        }
    }

    error = racing_wrap(atan2f(-(aim[0] - x), -(aim[1] - z)) - s->yaw);
    if (ordinary) {
        if (error > 0.08f) in->buttons |= P2E_PAD_LEFT;
        if (error < -0.08f) in->buttons |= P2E_PAD_RIGHT;
        if (speed < target) in->buttons |= P2E_PAD_CROSS;
        else if (speed > target + 1.5f) in->buttons |= P2E_PAD_SQUARE;
    } else if (careful) {
        float steer = -error * 2.5f;
        in->left_x = steer > 1.0f ? 1.0f : steer < -1.0f ? -1.0f : steer;
        if (speed < target) in->buttons |= P2E_PAD_CROSS;
        else if (speed > target + 1.5f) in->buttons |= P2E_PAD_SQUARE;
    } else {
        in->buttons |= P2E_PAD_CROSS;
        if (error > 0.3f) in->buttons |= P2E_PAD_LEFT;
        if (error < -0.3f) in->buttons |= P2E_PAD_RIGHT;
    }
    /* Against a wall and not moving: back off. */
    if (s->control && fabsf(speed) < 1.5f && r->since > 300u && (r->step / 45u) % 2u) {
        in->buttons = P2E_PAD_SQUARE;
        in->left_x = -in->left_x;
    }
}

/* The buttons for the next step. */
static inline P2eInput racing_input(RacingReplay *r, const P2eWorld *w)
{
    P2eInput in = {0, 0.0f, 0.0f, 0.0f, 0.0f};
    const int state = p2e_var(w, RK_V_STATE);
    r->shot = NULL;
    if (!r->step) racing_find(r, w);
    r->step++;
    if (state != r->state) {
        r->state = state;
        r->since = 0;
    }
    r->since++;
    if (r->step > 1u) racing_watch(r, w);
    if (r->failed || r->done) return in;
    if (r->step > RK_TIMEOUT) {
        r->failed = 1;
        return in;
    }
    switch (state) {
    case RK_MENU:
        if (r->since == 60u) r->shot = "menu";
        if (r->since == 90u) in.buttons = P2E_PAD_CROSS;
        break;
    case RK_COUNTDOWN:
        if (r->since == 110u) r->shot = "start";
        break;
    case RK_RACE:
        racing_drive(r, w, &in);
        if (r->since == 60u * 34u) r->shot = "racing";
        break;
    case RK_RESULTS: {
        int i, all = 1;
        if (!r->results_seen) {
            r->results_seen = 1;
            r->place_at_finish = r->place[0];
        }
        for (i = 0; i < RK_CARS; i++) all &= r->finish[i] != 0;
        /* Waits for everyone, but not for ever. */
        if (!r->done && (all || r->since > 60u * 90u)) {
            r->done = 1;
            r->shot = "results";
        }
        break;
    }
    default: r->failed = 1;
    }
    return in;
}

/* The race as lines of text: the order, then each car's laps in steps. */
static inline int racing_report(const RacingReplay *r, int line, char *out, size_t size)
{
    if (line == 0) {
        int place, i, at = snprintf(out, size, "order=");
        for (place = 1; place <= RK_CARS; place++)
            for (i = 0; i < RK_CARS; i++)
                if (r->place[i] == (uint32_t)place) at += snprintf(out + at, size - (size_t)at, "%d", i);
        snprintf(out + at, size - (size_t)at, " laps=%u%u%u%u", (unsigned)r->laps[0], (unsigned)r->laps[1],
                 (unsigned)r->laps[2], (unsigned)r->laps[3]);
        return 1;
    }
    if (line > RK_CARS) return 0;
    snprintf(out, size, "car=%d lap1=%u lap2=%u lap3=%u finish=%u", line - 1, (unsigned)r->lap[line - 1][0],
             (unsigned)r->lap[line - 1][1], (unsigned)r->lap[line - 1][2], (unsigned)r->finish[line - 1]);
    return 1;
}

#endif
