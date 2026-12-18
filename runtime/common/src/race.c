/* The track and the race (C22): a checkpoint is a gate across the track at its
 * point, crossed by the movement of a step, so that no speed skips it, and only
 * forwards. A lap counts when every checkpoint was crossed in order and then
 * the line. The track is read once, when the scene starts. */
#include "internal.h"

#if P2E_FEATURE_VEHICLES

#include <math.h>
#include <string.h>

#define GATE_HEIGHT 4.0f    /* above or below its point, a gate is missed */
#define WRONG_STEPS 30u     /* half a second */
#define PROGRESS_STEP 1.0f  /* metres that count as getting on */
#define NEAR_BEHIND 2u
#define NEAR_AHEAD 4u

static const P2eTrackPoint *track_of(const P2eWorld *w) { return (const P2eTrackPoint *)p2e_section(w->scene, P2E_SEC_TRACK_POINT); }

void p2e_track_direction(const float previous[3], const float at[3], const float next[3], float out[3])
{
    float x = next[0] - previous[0], z = next[2] - previous[2], length = sqrtf(x * x + z * z);
    if (length <= 1e-4f) { /* a hairpin of two: towards the next */
        x = next[0] - at[0];
        z = next[2] - at[2];
        length = sqrtf(x * x + z * z);
    }
    out[0] = length > 1e-4f ? x / length : 0.0f;
    out[1] = 0.0f;
    out[2] = length > 1e-4f ? z / length : -1.0f;
}

void p2e_race_init(P2eWorld *w)
{
    struct P2eVehicles *v = w->vehicles;
    const P2eTrackPoint *record = track_of(w);
    uint32_t i, k;
    v->points = p2e_count(w->scene, P2E_SEC_TRACK_POINT);
    v->checkpoints = 0;
    for (i = 0; i < v->points; i++) {
        for (k = 0; k < 3; k++) v->point[i][k] = w->matrices[record[i].entity].m[12 + k];
        if (record[i].flags & P2E_TRACK_CHECKPOINT) v->gate[v->checkpoints++] = (uint8_t)i;
    }
    v->along[0] = 0.0f;
    for (i = 0; i < v->points; i++) {
        const float *at = v->point[i], *next = v->point[(i + 1u) % v->points];
        const float x = next[0] - at[0], z = next[2] - at[2];
        v->along[i + 1u] = v->along[i] + sqrtf(x * x + z * z);
        p2e_track_direction(v->point[(i + v->points - 1u) % v->points], at, next, v->direction[i]);
    }
    for (i = 0; i < v->points; i++) { /* the turn from one leg into the next */
        const float *before = v->point[(i + v->points - 1u) % v->points], *at = v->point[i],
                    *next = v->point[(i + 1u) % v->points];
        const float ax = at[0] - before[0], az = at[2] - before[2], bx = next[0] - at[0], bz = next[2] - at[2];
        const float in = sqrtf(ax * ax + az * az), out = sqrtf(bx * bx + bz * bz);
        const float turn = fabsf(atan2f(ax * bz - az * bx, ax * bx + az * bz));
        v->radius[i] = turn < 0.05f ? 0.0f : (in < out ? in : out) / turn;
    }
}

static float level_distance2(const float a[3], const float b[3])
{
    const float x = a[0] - b[0], z = a[2] - b[2];
    return x * x + z * z;
}

/* The level distance, squared, from `at` to the leg that starts at point
 * `from`, and in `part` how far along it the closest place is. */
static float leg_distance2(const struct P2eVehicles *v, const float at[3], uint32_t from, float *part)
{
    const uint32_t to = (from + 1u) % v->points;
    const float x = v->point[to][0] - v->point[from][0], z = v->point[to][2] - v->point[from][2];
    const float length2 = x * x + z * z;
    const float along = length2 > 0.0f
                            ? p2e_clamp(((at[0] - v->point[from][0]) * x + (at[2] - v->point[from][2]) * z) / length2,
                                        0.0f, 1.0f)
                            : 0.0f;
    const float foot[3] = {v->point[from][0] + x * along, 0.0f, v->point[from][2] + z * along};
    if (part) *part = along;
    return level_distance2(foot, at);
}

/* Looks at `count` points from `first` on, and keeps as `best` the one whose
 * legs pass closest, of two as close the nearer point. By the legs, a car half
 * way along a long one is not taken for being somewhere else. */
static void search(const struct P2eVehicles *v, const float at[3], uint32_t first, uint32_t count, float *leg,
                   float *point, uint32_t *best)
{
    float before = leg_distance2(v, at, (first + v->points - 1u) % v->points, NULL);
    uint32_t n;
    for (n = 0; n < count; n++) {
        const uint32_t i = (first + n) % v->points;
        const float after = leg_distance2(v, at, i, NULL);
        const float l = before < after ? before : after, p = level_distance2(v->point[i], at);
        if (l < *leg || (l == *leg && p < *point)) {
            *leg = l;
            *point = p;
            *best = i;
        }
        before = after;
    }
}

/* The point of the nearest leg, looked for around `near` first: where the track
 * passes close to itself, a car stays on its own part. */
static uint32_t nearest_point(const P2eWorld *w, const float at[3], uint32_t near)
{
    const struct P2eVehicles *v = w->vehicles;
    uint32_t best = near;
    float leg = 1e30f, point = 1e30f, limit;
    search(v, at, (near + v->points * NEAR_BEHIND - NEAR_BEHIND) % v->points, NEAR_BEHIND + NEAR_AHEAD + 1u, &leg,
           &point, &best);
    limit = 2.0f * track_of(w)[best].half_width + 10.0f;
    if (leg <= limit * limit) return best;
    search(v, at, 0, v->points, &leg, &point, &best);
    return best;
}

void p2e_race_enter(const P2eWorld *w, P2eVehicleState *s)
{
    const struct P2eVehicles *v = w->vehicles;
    float leg = 1e30f, point = 1e30f;
    s->checkpoint = v->points ? 1u : 0u;
    s->best_progress = -1e30f;
    if (!v->points) return;
    s->point = 0;
    search(v, s->position, 0, v->points, &leg, &point, &s->point);
    s->best_point = s->point;
}

/* How far round the lap a position is, from point 0, in metres: on whichever of
 * the two legs at its nearest point it is closer to. */
static float lap_distance(const struct P2eVehicles *v, const float at[3], uint32_t near)
{
    float closest = 1e30f, distance = 0.0f;
    uint32_t leg;
    for (leg = 0; leg < 2u; leg++) {
        const uint32_t from = leg ? near : (near + v->points - 1u) % v->points;
        float part;
        const float d = leg_distance2(v, at, from, &part);
        if (d <= closest) closest = d, distance = v->along[from] + part * (v->along[from + 1u] - v->along[from]);
    }
    return distance;
}

float p2e_race_distance(const P2eWorld *w, const P2eVehicleState *s)
{
    return lap_distance(w->vehicles, s->position, s->point);
}

/* The point that starts the leg `distance` metres round the lap is on. */
static uint32_t point_behind(const struct P2eVehicles *v, float distance)
{
    uint32_t i;
    for (i = 0; i + 1u < v->points && v->along[i + 1u] <= distance; i++) {}
    return i;
}

/* Metres raced: the laps, and where the next gate is less what is left to it. */
static float progress_of(const P2eWorld *w, const P2eVehicleState *s)
{
    const struct P2eVehicles *v = w->vehicles;
    const float lap = v->along[v->points];
    const float gate = s->checkpoint ? v->along[v->gate[s->checkpoint]] : lap;
    float left = gate - lap_distance(v, s->position, s->point);
    if (left < 0.0f) left += lap;
    if (left >= lap) left -= lap;
    return (float)s->lap * lap + gate - left;
}

/* Where on the step from `was` to `now` the gate was crossed forwards, 0 to 1,
 * or -1. */
static float crossing(const P2eWorld *w, uint32_t point, const float was[3], const float now[3])
{
    const struct P2eVehicles *v = w->vehicles;
    const float *gate = v->point[point], *forward = v->direction[point];
    const float before = (was[0] - gate[0]) * forward[0] + (was[2] - gate[2]) * forward[2];
    const float after = (now[0] - gate[0]) * forward[0] + (now[2] - gate[2]) * forward[2];
    float at, x, y, z;
    if (!(before < 0.0f && after >= 0.0f)) return -1.0f;
    at = before / (before - after);
    x = was[0] + (now[0] - was[0]) * at - gate[0];
    y = was[1] + (now[1] - was[1]) * at - gate[1];
    z = was[2] + (now[2] - was[2]) * at - gate[2];
    if (fabsf(x * -forward[2] + z * forward[0]) > track_of(w)[point].half_width || fabsf(y) > GATE_HEIGHT) return -1.0f;
    return at;
}

/* The gates this step's movement went through. Returns 1 on finishing. `events` 0 is for a copy of a
 * state that only follows the track (p2e_race_follow): nothing is sent. */
static int gates(P2eWorld *w, P2eVehicleState *s, const float was[3], int events)
{
    const struct P2eVehicles *v = w->vehicles;
    float last = 0.0f;
    uint32_t count;
    for (count = 0; count < v->checkpoints; count++) {
        const uint32_t passed = s->checkpoint;
        const float at = crossing(w, v->gate[passed], was, s->position);
        if (at < last) break;
        last = at;
        s->checkpoint = (passed + 1u) % v->checkpoints;
        if (events) p2e_send(w, s->entity, P2E_EVENT_CHECKPOINT, (int32_t)passed);
        if (passed) continue;
        s->lap++;
        s->last_lap_steps = s->lap_steps;
        if (!s->best_lap_steps || s->lap_steps < s->best_lap_steps) s->best_lap_steps = s->lap_steps;
        s->lap_steps = 0;
        if (events) p2e_send(w, s->entity, P2E_EVENT_LAP, (int32_t)s->lap);
        if (s->lap >= w->scene->laps) {
            s->finish_steps = s->race_steps;
            return 1;
        }
    }
    return 0;
}

static void heading(const struct P2eVehicles *v, P2eVehicleState *s)
{
    const float x = s->velocity[0], z = s->velocity[2], speed = sqrtf(x * x + z * z);
    const float with = x * v->direction[s->point][0] + z * v->direction[s->point][2];
    if (speed > 2.0f && with < -0.5f * speed) {
        if (s->wrong_steps < WRONG_STEPS) s->wrong_steps++;
        if (s->wrong_steps >= WRONG_STEPS) s->wrong_way = 1;
    } else if (with > 0.2f * speed) {
        s->wrong_steps = 0;
        s->wrong_way = 0;
    }
}

/* Whether `a` is ahead of `b`: whoever finished, by when; then whoever has
 * started, by distance. */
static int ahead(const P2eVehicleState *a, float pa, const P2eVehicleState *b, float pb)
{
    if (!a->finish_steps != !b->finish_steps) return a->finish_steps != 0;
    if (a->finish_steps) return a->finish_steps < b->finish_steps;
    if (!a->race_steps != !b->race_steps) return a->race_steps != 0;
    return pa > pb;
}

void p2e_race_update(P2eWorld *w, float was[][3], const uint8_t *active)
{
    struct P2eVehicles *v = w->vehicles;
    float progress[P2E_MAX_VEHICLES];
    uint8_t finished[P2E_MAX_VEHICLES];
    uint32_t i, k;
    if (!v->points) return;
    for (i = 0; i < v->count; i++) {
        P2eVehicleState *s = &v->state[i];
        finished[i] = 0;
        if (active[i]) {
            s->point = nearest_point(w, s->position, s->point);
            if (!s->finish_steps && (s->race_steps || s->control)) {
                s->race_steps++;
                s->lap_steps++;
            }
            if (!s->finish_steps) finished[i] = (uint8_t)gates(w, s, was[i], 1);
            heading(v, s);
        }
        progress[i] = progress_of(w, s);
        if (!active[i]) continue;
        if (s->finish_steps || !s->control) {
            s->stall_steps = 0;
        } else if (progress[i] > s->best_progress + PROGRESS_STEP) {
            s->best_progress = progress[i];
            s->best_point = point_behind(v, lap_distance(v, s->position, s->point));
            s->stall_steps = 0;
        } else {
            s->stall_steps++;
        }
    }
    for (i = 0; i < v->count; i++) {
        uint32_t place = 1;
        for (k = 0; k < v->count; k++) {
            if (k == i) continue;
            if (ahead(&v->state[k], progress[k], &v->state[i], progress[i]) ||
                (k < i && !ahead(&v->state[i], progress[i], &v->state[k], progress[k])))
                place++;
        }
        v->state[i].place = place;
    }
    for (i = 0; i < v->count; i++)
        if (finished[i]) p2e_send(w, v->state[i].entity, P2E_EVENT_FINISH, (int32_t)v->state[i].place);
}

void p2e_race_put_back(P2eWorld *w, P2eVehicleState *s, float radius)
{
    const struct P2eVehicles *v = w->vehicles;
    const uint32_t point = s->best_point;
    int k;
    for (k = 0; k < 3; k++) {
        /* A little before the point, so that a gate there is crossed again. */
        s->position[k] = v->point[point][k] - v->direction[point][k];
        s->velocity[k] = 0.0f;
        s->up[k] = k == 1 ? 1.0f : 0.0f;
    }
    s->position[1] += radius + P2E_VEHICLE_CLEARANCE;
    s->yaw = atan2f(-v->direction[point][0], -v->direction[point][2]);
    s->grounded = (uint8_t)p2e_vehicle_ground(w, s->position, radius);
    s->point = point;
    s->stuck_steps = s->reverse_steps = s->stall_steps = 0;
    s->wrong_steps = 0;
    s->wrong_way = 0;
}

uint32_t p2e_race_laps(const P2eWorld *w) { return w->vehicles && w->vehicles->points ? w->scene->laps : 0u; }

uint32_t p2e_race_checkpoints(const P2eWorld *w) { return w->vehicles ? w->vehicles->checkpoints : 0u; }

/* Where on the track a state is, for a driver that has only the state to go by. */
void p2e_race_locate(const P2eWorld *w, P2eVehicleState *s)
{
    if (w->vehicles && w->vehicles->points) s->point = nearest_point(w, s->position, s->point);
}


/* A copy of a state follows the track as the race does for the world's own: where it is on it, and the
 * gates and laps its last movement (from `was`) went through. Nothing is sent. */
void p2e_race_follow(P2eWorld *w, P2eVehicleState *s, const float was[3])
{
    if (!w->vehicles || !w->vehicles->points) return;
    s->point = nearest_point(w, s->position, s->point);
    if (!s->finish_steps) gates(w, s, was, 0);
}

#endif
