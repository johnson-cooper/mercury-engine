/* The computer driver (C22): it steers for a place a little way along the
 * track, slows for the turns it can see coming, backs off what it ran into and,
 * after longer without getting on, is put back on the track. It reads only the
 * vehicle's own state and the track, so the same race runs the same way. */
#include "internal.h"

#if P2E_FEATURE_VEHICLES

#include <math.h>

#define LOOK_AHEAD 5.0f       /* metres, and */
#define LOOK_PER_SPEED 0.35f  /* seconds more at speed */
#define STEER_GAIN 2.5f       /* full lock at 23 degrees off */
#define CORNER_MARGIN 0.8f    /* of the speed a turn could just be taken at */
#define BRAKING_SHARE 0.6f    /* of the car's braking, planned with */
#define SIGHT 20.0f           /* metres beyond the stopping distance */
#define SLOWEST 2.5f          /* metres a second: it always gets there */
#define OVERSHOOT 30.0f       /* this far past a gate not crossed, it turns back */
#define STUCK_STEPS 60u
#define REVERSE_STEPS 60u
#define STALL_STEPS 360u

/* The place `distance` metres round the lap. */
static void along_track(const struct P2eVehicles *v, float distance, float out[3])
{
    const float lap = v->along[v->points];
    uint32_t i;
    float length, part;
    int k;
    while (lap > 0.0f && distance >= lap) distance -= lap;
    for (i = 0; i + 1u < v->points && v->along[i + 1u] <= distance; i++) {}
    length = v->along[i + 1u] - v->along[i];
    part = length > 0.0f ? (distance - v->along[i]) / length : 0.0f;
    for (k = 0; k < 3; k++)
        out[k] = v->point[i][k] + (v->point[(i + 1u) % v->points][k] - v->point[i][k]) * part;
}

/* The speed the turn at `point` can be taken at. */
static float corner_speed(const struct P2eVehicles *v, uint32_t point, const P2eVehicle *r)
{
    const float *before = v->point[(point + v->points - 1u) % v->points], *at = v->point[point],
                *after = v->point[(point + 1u) % v->points];
    const float ax = at[0] - before[0], az = at[2] - before[2], bx = after[0] - at[0], bz = after[2] - at[2];
    const float in = sqrtf(ax * ax + az * az), out = sqrtf(bx * bx + bz * bz);
    const float turn = fabsf(atan2f(ax * bz - az * bx, ax * bx + az * bz));
    float radius, reach;
    if (turn < 0.05f) return r->top_speed;
    radius = (in < out ? in : out) / turn;
    reach = radius * r->steer_rate;
    /* v / radius = the steering rate left at speed v. */
    return CORNER_MARGIN * reach / (1.0f + reach * (1.0f - r->steer_at_speed) / r->top_speed);
}

/* The most speed that still gets round everything in sight. */
static float safe_speed(const struct P2eVehicles *v, const P2eVehicle *r, float here, float speed)
{
    const float lap = v->along[v->points], sight = speed * speed / (2.0f * r->braking) + SIGHT;
    float best = r->top_speed;
    uint32_t i;
    for (i = 0; i < v->points; i++) {
        float distance = v->along[i] - here, corner, allowed;
        if (distance < -LOOK_AHEAD) distance += lap; /* a turn just entered still counts */
        if (distance > lap - LOOK_AHEAD) distance -= lap;
        if (distance > sight) continue;
        corner = corner_speed(v, i, r);
        allowed = sqrtf(corner * corner + 2.0f * r->braking * BRAKING_SHARE * (distance > 0.0f ? distance : 0.0f));
        if (allowed < best) best = allowed;
    }
    return best;
}

void p2e_driver_controls(P2eWorld *w, P2eVehicleState *s, const P2eVehicle *r)
{
    const struct P2eVehicles *v = w->vehicles;
    const float speed = s->velocity[0] * -sinf(s->yaw) + s->velocity[2] * -cosf(s->yaw);
    float here, ahead, lap, error, target, aim[3];
    s->throttle = s->brake = s->steer = 0.0f;
    s->handbrake = 0;
    if (!v->points || !s->control) {
        s->stuck_steps = s->reverse_steps = 0;
        return;
    }
    if (s->stall_steps >= STALL_STEPS) p2e_race_put_back(w, s, r->radius);
    lap = v->along[v->points];
    here = p2e_race_distance(w, s);
    ahead = LOOK_AHEAD + LOOK_PER_SPEED * fabsf(speed);
    if (!s->finish_steps) {
        /* Not past the next checkpoint: a turn cut too far would miss it. */
        const uint32_t gate = v->gate[s->checkpoint];
        float to_gate = v->along[gate] - here;
        if (to_gate < 0.0f) to_gate += lap;
        if (to_gate > lap - OVERSHOOT && to_gate < lap - 1.0f) {
            /* Gone by it without crossing: back to a place before it. */
            ahead = to_gate - 8.0f;
            if (ahead < 0.0f) ahead += lap;
        } else if (to_gate < lap - 1.0f && ahead > to_gate + 3.0f) {
            ahead = to_gate + 3.0f;
        }
    }
    along_track(v, here + ahead, aim);
    error = atan2f(-(aim[0] - s->position[0]), -(aim[2] - s->position[2])) - s->yaw;
    while (error > 3.14159265f) error -= 6.28318531f;
    while (error < -3.14159265f) error += 6.28318531f;
    s->steer = p2e_clamp(-error * STEER_GAIN, -1.0f, 1.0f);

    if (s->reverse_steps) { /* backing off, with the lock the other way */
        s->reverse_steps--;
        s->brake = 1.0f;
        s->steer = -s->steer;
        return;
    }
    target = safe_speed(v, r, here, fabsf(speed)) * r->skill;
    if (s->finish_steps) target *= 0.5f; /* rolls on, out of the way */
    if (fabsf(error) > 1.2f && target > 6.0f) target = 6.0f;
    if (target < SLOWEST) target = SLOWEST;
    if (speed < target) s->throttle = 1.0f;
    else if (speed > target + 1.5f) s->brake = 1.0f;
    if (s->throttle > 0.0f && fabsf(speed) < 1.0f) {
        if (++s->stuck_steps >= STUCK_STEPS) {
            s->stuck_steps = 0;
            s->reverse_steps = REVERSE_STEPS;
        }
    } else {
        s->stuck_steps = 0;
    }
}

#endif
