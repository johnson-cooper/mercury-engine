/* First-person character: an upright capsule that walks, climbs small steps,
 * jumps and slides along walls. The entity position is the eye. */
#include <float.h>
#include <math.h>
#include "internal.h"
#include "p2e/actors.h"
#include "p2e/query.h"

#define PITCH_LIMIT 1.4f
#define FALL_LIMIT 30.0f /* units below the spawn point that count as fallen out */
/* Overlap the upward clearance check allows, so that a wall being touched
 * or a ceiling that just fits does not count as a blocker. Far below the
 * smallest radius the loader accepts. */
#define SKIN 0.001f

void p2e_look_rotation(float q[4], float yaw, float pitch)
{
    const float cy = cosf(yaw * 0.5f), sy = sinf(yaw * 0.5f);
    const float cp = cosf(pitch * 0.5f), sp = sinf(pitch * 0.5f);
    q[0] = cy * sp;
    q[1] = sy * cp;
    q[2] = -sy * sp;
    q[3] = cy * cp;
}

static void look(P2eWorld *w, const P2eFpsPlayer *p, const P2ePlayerState *s)
{
    p2e_look_rotation(w->entities[p->entity].rotation, s->yaw, s->pitch);
}

void p2e_fps_init(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s)
{
    const float *position = w->entities[p->entity].position;
    const float *m = w->matrices[p->entity].m;
    const float length = sqrtf(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
    int k;
    for (k = 0; k < 3; k++) s->spawn3[k] = position[k];
    if (length > 0.0f) {
        s->yaw = atan2f(m[8], m[10]); /* forward is the negated third column */
        s->pitch = asinf(p2e_clamp(-m[9] / length, -1.0f, 1.0f));
    }
    s->spawn_yaw = s->yaw;
}

/* The slot's state and entity, or NULL: slot 0 is the authored player, slot 1
 * needs a bound set. */
static const P2ePlayerState *actor_state(const P2eWorld *w, uint32_t slot, uint32_t *entity)
{
    const P2eFpsPlayer *p;
    if (!w || !w->scene || !p2e_count(w->scene, P2E_SEC_FPS_PLAYER)) return NULL;
    p = (const P2eFpsPlayer *)p2e_section(w->scene, P2E_SEC_FPS_PLAYER);
    if (slot == 0) {
        *entity = p->entity;
        return &w->player;
    }
    if (!w->actors || slot >= w->actors->count) return NULL;
    *entity = w->actors->slots[slot].entity;
    return &w->actors->others[slot - 1u];
}

int p2e_actor_aim(const P2eWorld *w, uint32_t slot, float origin[3], float direction[3])
{
    const P2ePlayerState *s;
    uint32_t entity = 0;
    float level;
    int k;
    if (!origin || !direction || !(s = actor_state(w, slot, &entity))) return 0;
    for (k = 0; k < 3; k++) origin[k] = w->entities[entity].position[k];
    level = cosf(s->pitch);
    direction[0] = -sinf(s->yaw) * level;
    direction[1] = sinf(s->pitch);
    direction[2] = -cosf(s->yaw) * level;
    return 1;
}

int p2e_aim(const P2eWorld *w, float origin[3], float direction[3]) { return p2e_actor_aim(w, 0, origin, direction); }

int p2e_actor_place(P2eWorld *w, uint32_t slot, const float eye[3], float yaw)
{
    P2ePlayerState *s;
    uint32_t entity = 0;
    int k;
    if (!eye || !isfinite(yaw) || !(s = (P2ePlayerState *)actor_state(w, slot, &entity))) return 0;
    if (w->entities[entity].parent >= 0) return 0;
    for (k = 0; k < 3; k++) if (!isfinite(eye[k])) return 0;
    for (k = 0; k < 3; k++) w->entities[entity].position[k] = eye[k];
    s->yaw = fmodf(yaw, 6.283185307f);
    s->pitch = 0.0f;
    s->rise = 0.0f;
    s->grounded = 0;
    ++s->warps;
    p2e_look_rotation(w->entities[entity].rotation, s->yaw, s->pitch);
    return 1;
}

int p2e_place_fps_player(P2eWorld *w, const float eye[3], float yaw) { return p2e_actor_place(w, 0, eye, yaw); }

void p2e_fps_respawn(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s)
{
    float *position = w->entities[p->entity].position;
    int k;
    for (k = 0; k < 3; k++) position[k] = s->spawn3[k];
    s->yaw = s->spawn_yaw;
    s->pitch = 0.0f;
    s->rise = 0.0f;
    s->grounded = 0;
    ++s->warps;
    look(w, p, s);
    p2e_play_sound(w, p->hurt_sound);
}

/* Resolve existing penetration (e.g. a moving door) before sweeping. */
static void separate(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s)
{
    float *position = w->entities[p->entity].position;
    const float low = p->step_height + p->radius, high = p->height - p->radius;
    int pass, sphere;
    for (pass = 0; pass < 3; pass++) {
        int touched = 0;
        for (sphere = low < high ? 0 : 1; sphere < 2; sphere++) {
            const float height = (sphere ? high : low) - p->eye_height;
            float center[3], before[3];
            center[0] = before[0] = position[0];
            center[1] = before[1] = position[1] + height;
            center[2] = before[2] = position[2];
            if (!p2e_world_collide_sphere(w, center, p->radius)) continue;
            touched = 1;
            position[0] += center[0] - before[0];
            position[2] += center[2] - before[2];
            if (sphere && center[1] < before[1]) { /* head against a ceiling */
                position[1] += center[1] - before[1];
                if (s->rise > 0.0f) s->rise = 0.0f;
            }
        }
        if (!touched) break;
    }
}

/* First blocker for either sample. Negative means fail closed. */
static float body_fraction(const P2eWorld *w, const P2eFpsPlayer *p, const float delta[3], float radius,
                           float n[3])
{
    const float *position = w->entities[p->entity].position;
    const float low = p->step_height + p->radius, high = p->height - p->radius;
    float fraction = 1.0f;
    int sphere, k;
    for (sphere = low < high ? 0 : 1; sphere < 2; sphere++) {
        const float height = (sphere ? high : low) - p->eye_height;
        const float center[3] = {position[0], position[1] + height, position[2]};
        P2eQueryHit hit;
        const P2eQueryResult result = p2e_query_sphere(w, center, delta, radius, P2E_QUERY_ALL, &hit);
        if (result == P2E_QUERY_INVALID) return -1.0f;
        if (result == P2E_QUERY_HIT && hit.fraction < fraction) {
            fraction = hit.fraction;
            for (k = 0; k < 3; k++) n[k] = hit.normal[k];
        }
    }
    return fraction;
}

/* Sweep both existing body samples, leaving the step below the lower one
 * for ground(). Recast the remaining slide after each contact. If all three
 * passes are used, keep the last tested position and discard the remainder. */
static void slide(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s, float delta[3])
{
    float *position = w->entities[p->entity].position;
    int pass, k;
    for (pass = 0; pass < 3; pass++) {
        float fraction, n[3] = {0}, into;
        if (delta[0] == 0.0f && delta[1] == 0.0f && delta[2] == 0.0f) return;
        fraction = body_fraction(w, p, delta, p->radius, n);
        if (fraction < 0.0f) return;
        for (k = 0; k < 3; k++) position[k] += delta[k] * fraction;
        if (fraction >= 1.0f) return;

        /* A steep face is a wall. Project horizontally so pressing into it
         * cannot convert forward motion into a climb. */
        if (n[1] < P2E_GROUND_NORMAL && n[1] > -P2E_GROUND_NORMAL) {
            const float x = delta[0] * n[0], z = delta[2] * n[2];
            into = x + z;
            if (into < 0.0f) {
                /* Leave room for projection roundoff. A tiny inward remainder
                 * can otherwise hit the same wall at zero on every recast. */
                const float margin = 4.0f * FLT_EPSILON * (fabsf(x) + fabsf(z));
                into = (into - margin) / (n[0] * n[0] + n[2] * n[2]);
                delta[0] -= into * n[0];
                delta[2] -= into * n[2];
            }
        } else if (n[1] < 0.0f && s->rise > 0.0f) {
            s->rise = 0.0f;
        }
        /* Gravity still slides down a steep face. */
        into = delta[0] * n[0] + delta[1] * n[1] + delta[2] * n[2];
        if (into < 0.0f) {
            for (k = 0; k < 3; k++) delta[k] -= into * n[k];
        }
        for (k = 0; k < 3; k++) delta[k] *= 1.0f - fraction;
    }
}

/* Snap to walkable ground below, or step up onto it. Return zero, leaving
 * the position alone, if the body does not fit up there. A walker already
 * squeezed under something rises only as far as it can, provided that is no
 * lower than from_y, its height before this substep. */
static int ground(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s, int was_grounded, int squeezed, float from_y)
{
    static const float down[3] = {0.0f, -1.0f, 0.0f};
    float *position = w->entities[p->entity].position;
    const float feet = position[1] - p->eye_height;
    /* Reconstructing the bottom of the lower sphere after a capped fall
     * can round below its contact. Lift the start by a few float ULPs,
     * keeping the same lower endpoint. */
    const float margin = 2.0f * FLT_EPSILON * (fabsf(position[1]) + p->height);
    const float reach = margin + p->step_height + (was_grounded ? p->step_height : 0.02f);
    const P2eQueryFilter walkable = {P2E_QUERY_ALL, P2E_GROUND_NORMAL};
    P2eQueryHit hit;
    float origin[3], target;
    s->grounded = 0;
    if (s->rise > 0.0f) return 1;
    origin[0] = position[0];
    origin[1] = feet + p->step_height + margin;
    origin[2] = position[2];
    if (p2e_query_ray(w, origin, down, reach, walkable, &hit) != P2E_QUERY_HIT) return 1;
    target = origin[1] - reach * hit.fraction + p->eye_height;
    if (target > position[1]) {
        const float up[3] = {0.0f, target - position[1], 0.0f};
        float n[3];
        const float fraction = body_fraction(w, p, up, p->radius - SKIN, n);
        if (fraction < 1.0f) {
            target = position[1] + up[1] * fraction;
            if (fraction < 0.0f || !squeezed || target < from_y - SKIN) return 0;
        }
    }
    position[1] = target;
    s->rise = 0.0f;
    s->grounded = 1;
    return 1;
}

void p2e_fps_update(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s, float dt, const P2eInput *input,
                    uint32_t pressed)
{
    float *position = w->entities[p->entity].position;
    const uint32_t held = input->buttons;
    float side = input->left_x, ahead = -input->left_y, length, vx, vz, sine, cosine, travel;
    const float unit = p->radius * 0.5f;
    float mx, mz;
    int steps, i, squeezed = 0, retries = 0;
    if (held & P2E_PAD_LEFT) side = -1.0f;
    if (held & P2E_PAD_RIGHT) side = 1.0f;
    if (held & P2E_PAD_UP) ahead = 1.0f;
    if (held & P2E_PAD_DOWN) ahead = -1.0f;
    side = p2e_clamp(side, -1.0f, 1.0f);
    ahead = p2e_clamp(ahead, -1.0f, 1.0f);
    length = sqrtf(side * side + ahead * ahead);
    if (length > 1.0f) {
        side /= length;
        ahead /= length;
    }
    s->yaw -= p2e_clamp(input->right_x, -1.0f, 1.0f) * p->turn_speed * dt;
    if (s->yaw > 3.14159265f) s->yaw -= 6.2831853f;
    if (s->yaw < -3.14159265f) s->yaw += 6.2831853f;
    s->pitch = p2e_clamp(s->pitch - p2e_clamp(input->right_y, -1.0f, 1.0f) * p->turn_speed * 0.7f * dt, -PITCH_LIMIT, PITCH_LIMIT);
    look(w, p, s);
    sine = sinf(s->yaw);
    cosine = cosf(s->yaw);
    vx = (side * cosine - ahead * sine) * p->move_speed;
    vz = (-side * sine - ahead * cosine) * p->move_speed;
    s->velocity[0] = vx;
    s->velocity[1] = vz;
    if ((pressed & P2E_PAD_CROSS) && s->grounded) {
        s->rise = p->jump_speed;
        s->grounded = 0;
        p2e_play_sound(w, p->jump_sound);
    }
    s->rise -= p->gravity * dt;
    if (s->rise < -p->max_fall) s->rise = -p->max_fall;

    travel = sqrtf(vx * vx + vz * vz) * dt;
    if (fabsf(s->rise * dt) > travel) travel = fabsf(s->rise * dt);
    steps = travel >= 32.0f * unit ? 32 : (int)(travel / unit) + 1;
    separate(w, p, s);
    mx = vx;
    mz = vz;
    for (i = 0; i < steps; i++) {
        const uint8_t was_grounded = s->grounded;
        const float part = dt / (float)steps, rise = s->rise;
        float delta[3] = {mx * part, rise * part, mz * part};
        const float before[3] = {position[0], position[1], position[2]};
        int k, held_back;
        slide(w, p, s, delta);
        if (ground(w, p, s, was_grounded, squeezed, before[1])) continue;

        /* The step does not fit, so undo the substep. If standing still would
         * be refused too, a door or a lift has already squeezed the walker:
         * take the substep again, allowing for that. Otherwise the step is a
         * wall: take it again one axis at a time to slide along it, with at
         * most two retries per tick. */
        for (k = 0; k < 3; k++) position[k] = before[k];
        held_back = !squeezed && !ground(w, p, s, was_grounded, 0, before[1]);
        for (k = 0; k < 3; k++) position[k] = before[k];
        s->grounded = was_grounded;
        s->rise = rise;
        if (held_back) {
            squeezed = 1;
        } else if (++retries > 2) {
            s->rise = 0.0f;
            break;
        } else {
            mx = retries == 1 ? vx : 0.0f;
            mz = retries == 1 ? 0.0f : vz;
        }
        i--;
    }
    if (position[1] < s->spawn3[1] - FALL_LIMIT) p2e_fps_respawn(w, p, s);
}

void p2e_actor_move(P2eWorld *w, uint32_t slot, const P2eInput *input, uint32_t pressed)
{
    uint32_t entity = 0;
    P2ePlayerState *s;
    P2eFpsPlayer p;
    if (!input || !(s = (P2ePlayerState *)actor_state(w, slot, &entity)) || !p2e_enabled(w, entity)) return;
    p = *(const P2eFpsPlayer *)p2e_section(w->scene, P2E_SEC_FPS_PLAYER);
    p.entity = entity;
    p.jump_sound = p.hurt_sound = P2E_NONE;
    p2e_fps_update(w, &p, s, 1.0f / 60.0f, input, pressed);
}
