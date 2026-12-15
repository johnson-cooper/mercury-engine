/* First-person character: an upright capsule that walks, climbs small steps,
 * jumps and slides along walls. The entity position is the eye. */
#include <math.h>
#include "internal.h"
#include "p2e/query.h"

#define PITCH_LIMIT 1.4f
#define FALL_LIMIT 30.0f /* units below the spawn point that count as fallen out */
#define GROUND_NORMAL 0.6f

static void look(P2eWorld *w, const P2eFpsPlayer *p)
{
    float *q = w->entities[p->entity].rotation;
    const float cy = cosf(w->player.yaw * 0.5f), sy = sinf(w->player.yaw * 0.5f);
    const float cp = cosf(w->player.pitch * 0.5f), sp = sinf(w->player.pitch * 0.5f);
    q[0] = cy * sp;
    q[1] = sy * cp;
    q[2] = -sy * sp;
    q[3] = cy * cp;
}

void p2e_fps_init(P2eWorld *w, const P2eFpsPlayer *p)
{
    const float *position = w->entities[p->entity].position;
    const float *m = w->matrices[p->entity].m;
    const float length = sqrtf(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
    int k;
    for (k = 0; k < 3; k++) w->player.spawn3[k] = position[k];
    if (length > 0.0f) {
        w->player.yaw = atan2f(m[8], m[10]); /* forward is the negated third column */
        w->player.pitch = asinf(p2e_clamp(-m[9] / length, -1.0f, 1.0f));
    }
    w->player.spawn_yaw = w->player.yaw;
}

void p2e_fps_respawn(P2eWorld *w, const P2eFpsPlayer *p)
{
    float *position = w->entities[p->entity].position;
    int k;
    for (k = 0; k < 3; k++) position[k] = w->player.spawn3[k];
    w->player.yaw = w->player.spawn_yaw;
    w->player.pitch = 0.0f;
    w->player.rise = 0.0f;
    w->player.grounded = 0;
    look(w, p);
    p2e_play_sound(w, p->hurt_sound);
}

/* Resolve existing penetration (e.g. a moving door) before sweeping. */
static void separate(P2eWorld *w, const P2eFpsPlayer *p)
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
                if (w->player.rise > 0.0f) w->player.rise = 0.0f;
            }
        }
        if (!touched) break;
    }
}

/* Sweep both existing body samples, leaving the step below the lower one
 * for ground(). Recast the remaining slide after each contact. If all three
 * passes are used, keep the last tested position and discard the remainder. */
static void slide(P2eWorld *w, const P2eFpsPlayer *p, float delta[3])
{
    float *position = w->entities[p->entity].position;
    const float low = p->step_height + p->radius, high = p->height - p->radius;
    int pass, sphere, k;
    for (pass = 0; pass < 3; pass++) {
        float fraction = 1.0f, n[3] = {0};
        float into;
        if (delta[0] == 0.0f && delta[1] == 0.0f && delta[2] == 0.0f) return;
        for (sphere = low < high ? 0 : 1; sphere < 2; sphere++) {
            const float height = (sphere ? high : low) - p->eye_height;
            const float center[3] = {position[0], position[1] + height, position[2]};
            P2eQueryHit hit;
            const P2eQueryResult result = p2e_query_sphere(w, center, delta, p->radius, P2E_QUERY_ALL, &hit);
            if (result == P2E_QUERY_INVALID) return;
            if (result == P2E_QUERY_HIT && hit.fraction < fraction) {
                fraction = hit.fraction;
                for (k = 0; k < 3; k++) n[k] = hit.normal[k];
            }
        }
        for (k = 0; k < 3; k++) position[k] += delta[k] * fraction;
        if (fraction >= 1.0f) return;

        /* A steep face is a wall. Project horizontally so pressing into it
         * cannot convert forward motion into a climb. */
        if (n[1] < GROUND_NORMAL && n[1] > -GROUND_NORMAL) {
            into = (delta[0] * n[0] + delta[2] * n[2]) / (n[0] * n[0] + n[2] * n[2]);
            if (into < 0.0f) {
                delta[0] -= into * n[0];
                delta[2] -= into * n[2];
            }
        } else if (n[1] < 0.0f && w->player.rise > 0.0f) {
            w->player.rise = 0.0f;
        }
        /* Gravity still slides down a steep face. */
        into = delta[0] * n[0] + delta[1] * n[1] + delta[2] * n[2];
        if (into < 0.0f) {
            for (k = 0; k < 3; k++) delta[k] -= into * n[k];
        }
        for (k = 0; k < 3; k++) delta[k] *= 1.0f - fraction;
    }
}

static void ground(P2eWorld *w, const P2eFpsPlayer *p, int was_grounded)
{
    static const float down[3] = {0.0f, -1.0f, 0.0f};
    float *position = w->entities[p->entity].position;
    const float feet = position[1] - p->eye_height;
    /* From step height above the feet; while walking, also reach a step below. */
    const float reach = p->step_height + (was_grounded ? p->step_height : 0.02f);
    const P2eQueryFilter walkable = {P2E_QUERY_ALL, GROUND_NORMAL};
    P2eQueryHit hit;
    float origin[3];
    w->player.grounded = 0;
    if (w->player.rise > 0.0f) return;
    origin[0] = position[0];
    origin[1] = feet + p->step_height;
    origin[2] = position[2];
    if (p2e_query_ray(w, origin, down, reach, walkable, &hit) != P2E_QUERY_HIT) return;
    position[1] = origin[1] - reach * hit.fraction + p->eye_height;
    w->player.rise = 0.0f;
    w->player.grounded = 1;
}

void p2e_fps_update(P2eWorld *w, const P2eFpsPlayer *p, float dt, const P2eInput *input)
{
    P2ePlayerState *s = &w->player;
    float *position = w->entities[p->entity].position;
    const uint32_t held = input->buttons, pressed = held & ~w->previous_buttons;
    float side = input->left_x, ahead = -input->left_y, length, vx, vz, sine, cosine, travel;
    const float unit = p->radius * 0.5f;
    int steps, i;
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
    look(w, p);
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
    separate(w, p);
    for (i = 0; i < steps; i++) {
        const int was_grounded = s->grounded;
        const float part = dt / (float)steps;
        float delta[3] = {vx * part, s->rise * part, vz * part};
        slide(w, p, delta);
        ground(w, p, was_grounded);
    }
    if (position[1] < s->spawn3[1] - FALL_LIMIT) p2e_fps_respawn(w, p);
}
