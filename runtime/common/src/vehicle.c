/* Arcade vehicles (C22): each is one sphere that drives on the ground, tilts
 * with it, falls off ledges and slides along walls. The sphere only ever moves
 * by sweeps through the collision queries, so no speed takes it through a
 * wall. One fixed step, no allocation, the same result for the same inputs. */
#include "internal.h"

#if P2E_FEATURE_VEHICLES

#include <math.h>
#include <string.h>

#define GRAVITY 20.0f
#define MAX_FALL 40.0f
#define SNAP 0.5f          /* how far down the ground is followed */
#define SKIN 0.002f        /* short of a contact, along the motion */
#define NUDGE 0.002f       /* off a surface, so that sliding along it clears */
#define FULL_STEER 3.0f    /* below this speed a car turns less, at rest not at all */
#define UP_RATE 10.0f      /* a second: how fast the body takes the slope */
#define AIR_UP_RATE 2.0f
#define RESTITUTION 0.5f
#define FALL_LIMIT 50.0f   /* below where it started: it fell out of the level */

static const P2eVehicle *record_of(const P2eWorld *w, uint32_t i)
{
    return (const P2eVehicle *)p2e_section(w->scene, P2E_SEC_VEHICLE) + i;
}

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void cross(float out[3], const float a[3], const float b[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

size_t p2e_vehicles_memory(const P2eSceneHeader *s)
{
    return p2e_count(s, P2E_SEC_VEHICLE) || p2e_count(s, P2E_SEC_TRACK_POINT) ? P2E_ROUND_UP(sizeof(struct P2eVehicles)) : 0;
}

/* The parent's place in the world. The cooker allows only parents that neither
 * turn nor scale, so adding it is all there is to it. */
static void parent_offset(const P2eWorld *w, uint32_t entity, float out[3])
{
    const int32_t parent = w->entities[entity].parent;
    int k;
    for (k = 0; k < 3; k++) out[k] = parent < 0 ? 0.0f : w->matrices[parent].m[12 + k];
}

int p2e_vehicle_ground(const P2eWorld *w, float center[3], float radius)
{
    static const float down[3] = {0.0f, -1.0f, 0.0f};
    const P2eQueryFilter walkable = {P2E_QUERY_ALL, P2E_GROUND_NORMAL};
    const float above = radius + 0.5f, reach = above + radius + 3.0f;
    const float origin[3] = {center[0], center[1] + above, center[2]};
    P2eQueryHit hit;
    float target;
    if (p2e_query_ray(w, origin, down, reach, walkable, &hit) != P2E_QUERY_HIT) return 0;
    target = origin[1] - reach * hit.fraction + (radius + P2E_VEHICLE_CLEARANCE) / hit.normal[1];
    if (target > center[1]) center[1] = target;
    return 1;
}

/* The authored pose, as the transforms now stand. */
static void place(P2eWorld *w, P2eVehicleState *s, const P2eVehicle *r)
{
    const P2eEntity *e = &w->entities[r->entity];
    const float *q = e->rotation;
    float parent[3];
    int k;
    memset(s, 0, sizeof *s);
    s->entity = r->entity;
    parent_offset(w, r->entity, parent);
    for (k = 0; k < 3; k++) s->position[k] = parent[k] + e->position[k];
    s->position[1] += r->radius + P2E_VEHICLE_CLEARANCE - r->ride_height;
    s->yaw = atan2f(2.0f * (q[0] * q[2] + q[3] * q[1]), 1.0f - 2.0f * (q[0] * q[0] + q[1] * q[1]));
    s->up[1] = 1.0f;
    s->control = 1;
    if (p2e_vehicle_ground(w, s->position, r->radius)) s->grounded = 1;
    p2e_race_enter(w, s);
}

void p2e_vehicles_init(P2eWorld *w, uint8_t *arena)
{
    struct P2eVehicles *v = w->vehicles = (struct P2eVehicles *)arena;
    uint32_t i;
    memset(v, 0, sizeof *v);
    v->count = p2e_count(w->scene, P2E_SEC_VEHICLE);
    p2e_race_init(w);
    for (i = 0; i < v->count; i++) place(w, &v->state[i], record_of(w, i));
}

void p2e_vehicles_reset(P2eWorld *w, uint32_t entity)
{
    struct P2eVehicles *v = w->vehicles;
    uint32_t i;
    if (!v) return;
    p2e_update_transforms(w);
    for (i = 0; i < v->count; i++) {
        int32_t at;
        for (at = (int32_t)v->state[i].entity; at >= 0; at = w->entities[at].parent)
            if (at == (int32_t)entity) break;
        if (at >= 0) place(w, &v->state[i], record_of(w, i));
    }
}

/* --- Movement -------------------------------------------------------------- */

/* Moves the centre by `delta`, stopping short of what it meets and going on
 * along it. `velocity`, if given, loses its part into each surface met, and the
 * height part of a wall's normal is dropped so that no wall lifts a car. With
 * `climb`, ground it can drive on takes it up or down without slowing it.
 * Returns 1 if it met such ground. */
static int sweep(const P2eWorld *w, float center[3], float delta[3], float radius, uint32_t mask, float velocity[3],
                 int climb)
{
    int pass, k, ground = 0;
    for (pass = 0; pass < 4; pass++) {
        P2eQueryHit hit;
        P2eQueryResult result;
        float length, fraction, n[3], into, flat;
        if (fabsf(delta[0]) < 1e-6f && fabsf(delta[1]) < 1e-6f && fabsf(delta[2]) < 1e-6f) return ground;
        result = p2e_query_sphere(w, center, delta, radius, mask, &hit);
        if (result == P2E_QUERY_INVALID) return ground; /* fail closed */
        if (result == P2E_QUERY_MISS) {
            for (k = 0; k < 3; k++) center[k] += delta[k];
            return ground;
        }
        length = sqrtf(dot(delta, delta));
        fraction = hit.fraction - SKIN / length;
        if (fraction < 0.0f) fraction = 0.0f;
        for (k = 0; k < 3; k++) {
            center[k] += delta[k] * fraction + hit.normal[k] * NUDGE;
            delta[k] *= 1.0f - fraction;
            n[k] = hit.normal[k];
        }
        if (n[1] >= P2E_GROUND_NORMAL) {
            ground = 1;
            if (climb) {
                delta[1] = -(n[0] * delta[0] + n[2] * delta[2]) / n[1];
                continue;
            }
        }
        if (n[1] < P2E_GROUND_NORMAL && n[1] > -P2E_GROUND_NORMAL) { /* a wall */
            flat = sqrtf(n[0] * n[0] + n[2] * n[2]);
            n[0] /= flat;
            n[2] /= flat;
            n[1] = 0.0f;
        }
        into = dot(delta, n);
        if (into < 0.0f)
            for (k = 0; k < 3; k++) delta[k] -= into * n[k];
        if (velocity) {
            into = dot(velocity, n);
            if (into < 0.0f)
                for (k = 0; k < 3; k++) velocity[k] -= into * n[k];
        }
    }
    return ground;
}

/* Out of what already overlaps it: a door that shut on it, a level authored
 * too close. The way out is swept too, so it cannot lead through a wall. */
static void separate(const P2eWorld *w, float center[3], float radius)
{
    float target[3], delta[3];
    int k;
    memcpy(target, center, sizeof target);
    if (!p2e_world_collide_sphere(w, target, radius)) return;
    for (k = 0; k < 3; k++) delta[k] = target[k] - center[k];
    sweep(w, center, delta, radius * 0.5f, P2E_QUERY_STATIC, NULL, 0);
}

static float approach(float value, float target, float step)
{
    if (value < target) return value + step < target ? value + step : target;
    return value - step > target ? value - step : target;
}

/* The forward speed after a step of the controls. */
static float power(const P2eVehicle *r, float speed, float throttle, float brake, float dt)
{
    if (brake > 0.0f) {
        if (speed > 0.001f) return approach(speed, 0.0f, r->braking * brake * dt);
        if (speed >= -r->reverse_speed) return approach(speed, -r->reverse_speed, r->acceleration * brake * dt);
    } else if (throttle > 0.0f) {
        if (speed < 0.0f) return approach(speed, 0.0f, r->braking * throttle * dt);
        if (speed <= r->top_speed) return approach(speed, r->top_speed, r->acceleration * throttle * dt);
    } else {
        return approach(speed, 0.0f, r->drag * dt);
    }
    /* Faster than it goes by itself: pushed there. */
    return approach(speed, speed < 0.0f ? -r->reverse_speed : r->top_speed, r->drag * dt);
}

static void drive(P2eWorld *w, P2eVehicleState *s, const P2eVehicle *r, float dt)
{
    const float throttle = s->control ? s->throttle : 0.0f, brake = s->control ? s->brake : 0.0f;
    const float steer = s->control ? s->steer : 0.0f;
    const int handbrake = s->control && s->handbrake;
    static const float down[3] = {0.0f, -1.0f, 0.0f};
    const P2eQueryFilter walkable = {P2E_QUERY_ALL, P2E_GROUND_NORMAL};
    float delta[3], target_up[3] = {0.0f, 1.0f, 0.0f}, blend, length;
    P2eQueryHit hit;
    int k, grounded, landed;

    if (s->grounded) {
        float fx = -sinf(s->yaw), fz = -cosf(s->yaw);
        float forward = s->velocity[0] * fx + s->velocity[2] * fz, side, keep, part, rate;
        part = p2e_clamp(fabsf(forward) / r->top_speed, 0.0f, 1.0f);
        rate = r->steer_rate * (1.0f + (r->steer_at_speed - 1.0f) * part) * p2e_clamp(fabsf(forward) / FULL_STEER, 0.0f, 1.0f);
        /* Backwards the same lock turns the nose the other way. */
        s->yaw -= steer * rate * dt * (forward < 0.0f ? -1.0f : 1.0f);
        if (s->yaw > 3.14159265f) s->yaw -= 6.28318531f;
        if (s->yaw < -3.14159265f) s->yaw += 6.28318531f;
        fx = -sinf(s->yaw);
        fz = -cosf(s->yaw);
        forward = s->velocity[0] * fx + s->velocity[2] * fz;
        side = s->velocity[0] * -fz + s->velocity[2] * fx; /* to the right */
        forward = power(r, forward, throttle, brake, dt);
        keep = 1.0f - p2e_clamp((handbrake ? r->handbrake_grip : r->grip) * dt, 0.0f, 1.0f);
        side *= keep;
        s->velocity[0] = fx * forward - fz * side;
        s->velocity[2] = fz * forward + fx * side;
        s->velocity[1] = 0.0f;
    } else {
        s->velocity[1] -= GRAVITY * dt;
        if (s->velocity[1] < -MAX_FALL) s->velocity[1] = -MAX_FALL;
    }
    length = sqrtf(s->velocity[0] * s->velocity[0] + s->velocity[2] * s->velocity[2]);
    if (length > P2E_MAX_VEHICLE_SPEED) {
        s->velocity[0] *= P2E_MAX_VEHICLE_SPEED / length;
        s->velocity[2] *= P2E_MAX_VEHICLE_SPEED / length;
    }

    for (k = 0; k < 3; k++) delta[k] = s->velocity[k] * dt;
    /* Along the slope under it, not into it. */
    if (s->grounded && s->up[1] >= P2E_GROUND_NORMAL) delta[1] = -(s->up[0] * delta[0] + s->up[2] * delta[2]) / s->up[1];
    if (p2e_count(w->scene, P2E_SEC_COLLIDER)) separate(w, s->position, r->radius);
    landed = sweep(w, s->position, delta, r->radius, P2E_QUERY_ALL, s->velocity, s->grounded);

    /* The ground below, followed down as far as SNAP while driving. */
    grounded = 0;
    {
        const float ride = r->radius + P2E_VEHICLE_CLEARANCE;
        const float reach = ride / P2E_GROUND_NORMAL + SNAP;
        if ((s->velocity[1] <= 0.001f || landed) && p2e_query_ray(w, s->position, down, reach, walkable, &hit) == P2E_QUERY_HIT) {
            const float target = s->position[1] - reach * hit.fraction + ride / hit.normal[1];
            const float gap = s->position[1] - target;
            if (gap <= (s->grounded ? SNAP : 0.02f)) {
                const float move[3] = {0.0f, -gap, 0.0f};
                float rest[3];
                memcpy(rest, move, sizeof rest);
                /* A hair smaller: the floor it lands on is not in the way. */
                sweep(w, s->position, rest, r->radius * 0.98f, P2E_QUERY_ALL, NULL, 0);
                grounded = 1;
                s->velocity[1] = 0.0f;
                memcpy(target_up, hit.normal, sizeof target_up);
            }
        }
    }
    /* Landing: take the ground's slope at once, or the next step drives into it. */
    blend = p2e_clamp((grounded ? UP_RATE : AIR_UP_RATE) * dt, 0.0f, 1.0f);
    for (k = 0; k < 3; k++) s->up[k] += (target_up[k] - s->up[k]) * blend;
    length = sqrtf(dot(s->up, s->up));
    for (k = 0; k < 3; k++) s->up[k] = length > 0.0f ? s->up[k] / length : (float)(k == 1);
    s->grounded = (uint8_t)grounded;
}

/* --- Contact between vehicles ---------------------------------------------- */

/* Two that touch, or passed through each other within the step, are set apart
 * along the level line between them and exchange speed along it. */
static void collide_pair(const P2eWorld *w, P2eVehicleState *a, P2eVehicleState *b, const float was_a[3],
                         const float was_b[3], float ra, float rb)
{
    const float reach = ra + rb;
    float now[3], before[3], change[3], n[2], distance, level, needed, closest, at, speed, moved, delta[3], start[3];
    int k;
    for (k = 0; k < 3; k++) {
        now[k] = b->position[k] - a->position[k];
        before[k] = was_b[k] - was_a[k];
        change[k] = now[k] - before[k];
    }
    distance = sqrtf(dot(now, now));
    closest = dot(change, change);
    at = closest > 1e-12f ? p2e_clamp(-dot(before, change) / closest, 0.0f, 1.0f) : 1.0f;
    for (k = 0; k < 3; k++) delta[k] = before[k] + change[k] * at;
    closest = sqrtf(dot(delta, delta));
    if (distance >= reach) {
        float low = 0.0f, high = at;
        int step;
        if (closest >= reach * 0.9f || dot(before, before) < reach * reach) return;
        /* Fast enough to cross: back to where they first touched. */
        for (step = 0; step < 12; step++) {
            const float middle = (low + high) * 0.5f;
            for (k = 0; k < 3; k++) delta[k] = before[k] + change[k] * middle;
            if (dot(delta, delta) < reach * reach) high = middle;
            else low = middle;
        }
        for (k = 0; k < 3; k++) delta[k] = (was_a[k] + (a->position[k] - was_a[k]) * high) - a->position[k];
        sweep(w, a->position, delta, ra, P2E_QUERY_ALL, NULL, 0);
        for (k = 0; k < 3; k++) delta[k] = (was_b[k] + (b->position[k] - was_b[k]) * high) - b->position[k];
        sweep(w, b->position, delta, rb, P2E_QUERY_ALL, NULL, 0);
        for (k = 0; k < 3; k++) now[k] = b->position[k] - a->position[k];
    }
    level = sqrtf(now[0] * now[0] + now[2] * now[2]);
    if (level > 1e-4f) {
        n[0] = now[0] / level;
        n[1] = now[2] / level;
    } else { /* one on top of the other: aside */
        n[0] = cosf(a->yaw);
        n[1] = -sinf(a->yaw);
    }
    needed = reach * reach - now[1] * now[1];
    needed = (needed > 0.0f ? sqrtf(needed) : 0.0f) - level;
    if (needed > 0.0f) {
        /* Half each; what a wall keeps one from giving, the other gives. */
        memcpy(start, a->position, sizeof start);
        delta[0] = -n[0] * needed * 0.5f;
        delta[1] = 0.0f;
        delta[2] = -n[1] * needed * 0.5f;
        sweep(w, a->position, delta, ra, P2E_QUERY_ALL, NULL, 0);
        moved = (start[0] - a->position[0]) * n[0] + (start[2] - a->position[2]) * n[1];
        memcpy(start, b->position, sizeof start);
        delta[0] = n[0] * (needed - moved);
        delta[1] = 0.0f;
        delta[2] = n[1] * (needed - moved);
        sweep(w, b->position, delta, rb, P2E_QUERY_ALL, NULL, 0);
        moved += (b->position[0] - start[0]) * n[0] + (b->position[2] - start[2]) * n[1];
        if (needed - moved > 0.001f) {
            delta[0] = -n[0] * (needed - moved);
            delta[1] = 0.0f;
            delta[2] = -n[1] * (needed - moved);
            sweep(w, a->position, delta, ra, P2E_QUERY_ALL, NULL, 0);
        }
    }
    speed = (b->velocity[0] - a->velocity[0]) * n[0] + (b->velocity[2] - a->velocity[2]) * n[1];
    if (speed < 0.0f) { /* closing: equal weights, so what one loses the other gains */
        const float given = -(1.0f + RESTITUTION) * 0.5f * speed;
        a->velocity[0] -= n[0] * given;
        a->velocity[2] -= n[1] * given;
        b->velocity[0] += n[0] * given;
        b->velocity[2] += n[1] * given;
    }
}

/* --- The step -------------------------------------------------------------- */

/* The entity where the state says: on the ground, `ride_height` above it,
 * tilted with it. */
static void write_entity(P2eWorld *w, const P2eVehicleState *s, const P2eVehicle *r)
{
    P2eEntity *e = &w->entities[r->entity];
    const float ride = r->ride_height - (r->radius + P2E_VEHICLE_CLEARANCE);
    float forward[3] = {-sinf(s->yaw), 0.0f, -cosf(s->yaw)}, back[3], right[3], parent[3], along, length;
    int k;
    parent_offset(w, r->entity, parent);
    for (k = 0; k < 3; k++) e->position[k] = s->position[k] + s->up[k] * ride - parent[k];
    along = dot(forward, s->up);
    for (k = 0; k < 3; k++) forward[k] -= s->up[k] * along;
    length = sqrtf(dot(forward, forward));
    if (length <= 1e-6f) return;
    for (k = 0; k < 3; k++) forward[k] /= length, back[k] = -forward[k];
    cross(right, forward, s->up);
    p2e_quat_from_axes(e->rotation, right, s->up, back);
}

static void pad_controls(const P2eWorld *w, P2eVehicleState *s)
{
    const uint32_t held = w->input.buttons;
    float steer = p2e_clamp(w->input.left_x, -1.0f, 1.0f);
    if (held & P2E_PAD_LEFT) steer = -1.0f;
    if (held & P2E_PAD_RIGHT) steer = 1.0f;
    s->steer = steer;
    s->throttle = (held & P2E_PAD_CROSS) ? 1.0f : 0.0f;
    s->brake = (held & P2E_PAD_SQUARE) ? 1.0f : 0.0f;
    s->handbrake = (held & P2E_PAD_CIRCLE) ? 1 : 0;
}

void p2e_vehicles_update(P2eWorld *w, float dt)
{
    struct P2eVehicles *v = w->vehicles;
    float was[P2E_MAX_VEHICLES][3];
    uint8_t active[P2E_MAX_VEHICLES];
    uint32_t i, k;
    for (i = 0; i < v->count; i++) {
        P2eVehicleState *s = &v->state[i];
        const P2eVehicle *r = record_of(w, i);
        /* A disabled vehicle, or one in an unloaded sector, stays as it is. */
        active[i] = (uint8_t)p2e_enabled(w, s->entity);
        if (!active[i]) continue;
        if (r->driver == P2E_DRIVER_PAD) pad_controls(w, s);
        else if (r->driver == P2E_DRIVER_COMPUTER) p2e_driver_controls(w, s, r);
        memcpy(was[i], s->position, sizeof was[i]);
    }
    for (i = 0; i < v->count; i++)
        if (active[i]) drive(w, &v->state[i], record_of(w, i), dt);
    for (i = 0; i < v->count; i++)
        for (k = i + 1u; k < v->count; k++)
            if (active[i] && active[k])
                collide_pair(w, &v->state[i], &v->state[k], was[i], was[k], record_of(w, i)->radius,
                             record_of(w, k)->radius);
    p2e_race_update(w, was, active);
    for (i = 0; i < v->count; i++) {
        P2eVehicleState *s = &v->state[i];
        const P2eVehicle *r = record_of(w, i);
        const P2eEntity *authored;
        float parent[3];
        if (!active[i]) continue;
        authored = (const P2eEntity *)p2e_section(w->scene, P2E_SEC_ENTITY) + s->entity;
        parent_offset(w, s->entity, parent);
        if (s->position[1] < parent[1] + authored->position[1] - FALL_LIMIT) { /* out of the level */
            if (v->points) {
                p2e_race_put_back(w, s, r->radius);
            } else {
                P2eEntity *e = &w->entities[s->entity];
                memcpy(e->position, authored->position, sizeof e->position);
                memcpy(e->rotation, authored->rotation, sizeof e->rotation);
                place(w, s, r);
            }
        }
        write_entity(w, s, r);
    }
}

/* --- Scripts --------------------------------------------------------------- */

static uint32_t index_of(const P2eWorld *w, uint32_t entity)
{
    uint32_t i;
    for (i = 0; w->vehicles && i < w->vehicles->count; i++)
        if (w->vehicles->state[i].entity == entity) return i;
    return P2E_NONE;
}

const P2eVehicleState *p2e_vehicle(const P2eWorld *w, uint32_t entity)
{
    const uint32_t i = index_of(w, entity);
    return i == P2E_NONE ? NULL : &w->vehicles->state[i];
}

/* -1..1, and 0 for what is not a number. */
static int control_value(float *out, float value)
{
    if (!isfinite(value)) return 0;
    *out = p2e_clamp(value, -1.0f, 1.0f);
    return 1;
}

int p2e_vehicle_drive(P2eWorld *w, uint32_t entity, float throttle, float brake, float steer, int handbrake)
{
    const uint32_t i = index_of(w, entity);
    float t, b, s;
    P2eVehicleState *state;
    if (i == P2E_NONE || record_of(w, i)->driver != P2E_DRIVER_SCRIPT || !control_value(&t, throttle) ||
        !control_value(&b, brake) || !control_value(&s, steer))
        return 0;
    state = &w->vehicles->state[i];
    state->throttle = t > 0.0f ? t : 0.0f;
    state->brake = b > 0.0f ? b : 0.0f;
    state->steer = s;
    state->handbrake = handbrake != 0;
    return 1;
}

int p2e_vehicle_control(P2eWorld *w, uint32_t entity, int on)
{
    const uint32_t i = index_of(w, entity);
    if (i == P2E_NONE) return 0;
    w->vehicles->state[i].control = on != 0;
    return 1;
}

/* --- The network layer ----------------------------------------------------- */

int p2e_vehicle_restore(P2eWorld *w, const P2eVehicleState *state)
{
    const uint32_t i = state ? index_of(w, state->entity) : P2E_NONE;
    if (i == P2E_NONE) return 0;
    w->vehicles->state[i] = *state;
    return 1;
}

int p2e_vehicle_advance(P2eWorld *w, P2eVehicleState *state)
{
    const uint32_t i = state ? index_of(w, state->entity) : P2E_NONE;
    if (i == P2E_NONE) return 0;
    drive(w, state, record_of(w, i), 1.0f / 60.0f);
    return 1;
}

int p2e_vehicle_pose(P2eWorld *w, const P2eVehicleState *state)
{
    const uint32_t i = state ? index_of(w, state->entity) : P2E_NONE;
    if (i == P2E_NONE) return 0;
    write_entity(w, state, record_of(w, i));
    return 1;
}

int p2e_vehicle_computer(P2eWorld *w, P2eVehicleState *state, float skill)
{
    const uint32_t i = state ? index_of(w, state->entity) : P2E_NONE;
    P2eVehicle record;
    if (i == P2E_NONE) return 0;
    record = *record_of(w, i);
    if (skill > 0.0f && skill < 1.0f) record.skill *= skill;
    p2e_race_locate(w, state);
    p2e_driver_controls(w, state, &record);
    return 1;
}

int p2e_vehicle_follow(P2eWorld *w, P2eVehicleState *state, const float was[3])
{
    if (!state || !was || index_of(w, state->entity) == P2E_NONE) return 0;
    p2e_race_follow(w, state, was);
    return 1;
}

int p2e_vehicle_autodrive(P2eWorld *w, uint32_t entity)
{
    const uint32_t i = index_of(w, entity);
    if (i == P2E_NONE || record_of(w, i)->driver != P2E_DRIVER_SCRIPT) return 0;
    p2e_driver_controls(w, &w->vehicles->state[i], record_of(w, i));
    return 1;
}

float p2e_vehicle_speed(const P2eWorld *w, uint32_t entity)
{
    const P2eVehicleState *s = p2e_vehicle(w, entity);
    return s ? s->velocity[0] * -sinf(s->yaw) + s->velocity[2] * -cosf(s->yaw) : 0.0f;
}

#endif
