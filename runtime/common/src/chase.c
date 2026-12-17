/* The chase camera (C22): behind and above what it follows, catching up as
 * stiffly as it is set, and closer rather than through a wall. It keeps no
 * state of its own: where the camera entity is, is where it was. */
#include "internal.h"

#if P2E_FEATURE_VEHICLES

#include <math.h>
#include <string.h>

#define CAMERA_RADIUS 0.25f /* wider than the near plane reaches */
#define ANCHOR_HEIGHT 0.5f  /* the least the line of sight starts above its target */

/* The place the camera would be if it did not lag, in `at`, and what it looks
 * from and at. */
static void wanted(const P2eWorld *w, const P2eChaseCamera *c, float at[3], float anchor[3], float aim[3], float behind[2])
{
    const float *m = w->matrices[c->target].m;
    float x = m[8], z = m[10], length = sqrtf(x * x + z * z); /* its back, level */
    if (length > 1e-4f) x /= length, z /= length;
    else x = 0.0f, z = 1.0f;
    behind[0] = x;
    behind[1] = z;
    at[0] = m[12] + x * c->distance;
    at[1] = m[13] + c->height;
    at[2] = m[14] + z * c->distance;
    anchor[0] = aim[0] = m[12];
    anchor[2] = aim[2] = m[14];
    anchor[1] = m[13] + (c->height * 0.4f > ANCHOR_HEIGHT ? c->height * 0.4f : ANCHOR_HEIGHT);
    aim[1] = m[13] + c->height * 0.3f;
}

static int part_of(const P2eWorld *w, uint32_t entity, uint32_t root)
{
    int32_t at;
    for (at = (int32_t)entity; at >= 0; at = w->entities[at].parent)
        if (at == (int32_t)root) return 1;
    return 0;
}

/* Brings `at` in towards `anchor` until the line between them is clear. */
static void keep_clear(const P2eWorld *w, uint32_t target, const float anchor[3], float at[3])
{
    float delta[3];
    P2eQueryHit hit;
    int k;
    for (k = 0; k < 3; k++) delta[k] = at[k] - anchor[k];
    if (fabsf(delta[0]) + fabsf(delta[1]) + fabsf(delta[2]) < 1e-4f) return;
    if (p2e_query_sphere(w, anchor, delta, CAMERA_RADIUS, P2E_QUERY_ALL, &hit) != P2E_QUERY_HIT) return;
    /* What it follows may be a box itself, which is in nobody's way. */
    if (hit.type == P2E_QUERY_BOX && part_of(w, hit.index, target) &&
        p2e_query_sphere(w, anchor, delta, CAMERA_RADIUS, P2E_QUERY_STATIC, &hit) != P2E_QUERY_HIT)
        return;
    for (k = 0; k < 3; k++) at[k] = anchor[k] + delta[k] * hit.fraction;
}

static void look_at(float rotation[4], const float from[3], const float to[3], const float behind[2])
{
    float back[3], right[3], up[3], length;
    int k;
    for (k = 0; k < 3; k++) back[k] = from[k] - to[k];
    length = sqrtf(back[0] * back[0] + back[1] * back[1] + back[2] * back[2]);
    if (length < 1e-4f) back[0] = behind[0], back[1] = 0.0f, back[2] = behind[1], length = 1.0f;
    for (k = 0; k < 3; k++) back[k] /= length;
    /* right = up of the world x back, level. */
    right[0] = back[2];
    right[1] = 0.0f;
    right[2] = -back[0];
    length = sqrtf(right[0] * right[0] + right[2] * right[2]);
    if (length < 1e-4f) right[0] = behind[1], right[2] = -behind[0], length = 1.0f; /* straight above */
    right[0] /= length;
    right[2] /= length;
    up[0] = back[1] * right[2] - back[2] * right[1];
    up[1] = back[2] * right[0] - back[0] * right[2];
    up[2] = back[0] * right[1] - back[1] * right[0];
    p2e_quat_from_axes(rotation, right, up, back);
}

void p2e_chase_update(P2eWorld *w, float dt)
{
    const P2eChaseCamera *cameras = (const P2eChaseCamera *)p2e_section(w->scene, P2E_SEC_CHASE_CAMERA);
    uint32_t i;
    int k;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_CHASE_CAMERA); i++) {
        const P2eChaseCamera *c = &cameras[i];
        P2eEntity *e = &w->entities[c->entity];
        float at[3], anchor[3], aim[3], behind[2], part;
        if (!p2e_enabled(w, c->entity) || !p2e_enabled(w, c->target)) continue;
        wanted(w, c, at, anchor, aim, behind);
        part = p2e_clamp(c->stiffness * dt, 0.0f, 1.0f);
        for (k = 0; k < 3; k++) at[k] = e->position[k] + (at[k] - e->position[k]) * part;
        keep_clear(w, c->target, anchor, at);
        memcpy(e->position, at, sizeof e->position);
        look_at(e->rotation, at, aim, behind);
    }
}

void p2e_chase_show(P2eWorld *w, int on)
{
    const P2eChaseCamera *cameras = (const P2eChaseCamera *)p2e_section(w->scene, P2E_SEC_CHASE_CAMERA);
    const P2eEntity *authored = (const P2eEntity *)p2e_section(w->scene, P2E_SEC_ENTITY);
    uint32_t i;
    if (!p2e_count(w->scene, P2E_SEC_CHASE_CAMERA)) return;
    if (on) {
        p2e_chase_update(w, 1e6f);
    } else {
        for (i = 0; i < p2e_count(w->scene, P2E_SEC_CHASE_CAMERA); i++) {
            P2eEntity *e = &w->entities[cameras[i].entity];
            memcpy(e->position, authored[cameras[i].entity].position, sizeof e->position);
            memcpy(e->rotation, authored[cameras[i].entity].rotation, sizeof e->rotation);
        }
    }
    p2e_update_transforms(w);
}

#endif
