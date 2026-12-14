#include <math.h>
#include <string.h>
#include "p2e/runtime.h"

#define ROUND_UP(n) (((n) + (size_t)(P2E_ALIGN - 1u)) & ~(size_t)(P2E_ALIGN - 1u))

static const void *scene_array(const P2eSceneHeader *s, uint32_t offset)
{
    return (const uint8_t *)s + offset;
}

size_t p2e_world_memory(const P2ePak *pak, uint32_t scene_entry)
{
    const P2eSceneHeader *s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    const size_t n = s->entity_count;
    return ROUND_UP(n * sizeof(P2eEntity)) + ROUND_UP(n * sizeof(P2eMat4)) + ROUND_UP(n);
}

static void update_transforms(P2eWorld *w)
{
    uint32_t i;
    for (i = 0; i < w->scene->entity_count; i++) { /* parents precede children */
        const P2eEntity *e = &w->entities[i];
        p2e_mat4_from_trs(&w->matrices[i], e->position, e->rotation, e->scale);
        w->visible[i] = (uint8_t)((e->flags & P2E_ENTITY_ENABLED) != 0);
        if (e->parent >= 0) {
            p2e_mat4_mul(&w->matrices[i], &w->matrices[e->parent], &w->matrices[i]);
            w->visible[i] &= w->visible[e->parent];
        }
    }
}

P2eResult p2e_world_init(P2eWorld *w, const P2ePak *pak, uint32_t scene_entry, void *arena, size_t arena_size)
{
    uint8_t *at = (uint8_t *)arena;
    const P2eSceneHeader *s;
    size_t n;
    if (scene_entry >= pak->header->asset_count || pak->entries[scene_entry].type != P2E_ASSET_SCENE) return P2E_ERR_FORMAT;
    if (!arena || (uintptr_t)arena % P2E_ALIGN) return P2E_ERR_ALIGNMENT;
    if (arena_size < p2e_world_memory(pak, scene_entry)) return P2E_ERR_MEMORY;
    s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    n = s->entity_count;
    w->pak = pak;
    w->scene = s;
    w->entities = (P2eEntity *)at;
    at += ROUND_UP(n * sizeof(P2eEntity));
    w->matrices = (P2eMat4 *)at;
    at += ROUND_UP(n * sizeof(P2eMat4));
    w->visible = at;
    memcpy(w->entities, scene_array(s, s->entity_offset), n * sizeof(P2eEntity));
    update_transforms(w);
    return P2E_OK;
}

static void rotate(float q[4], int axis, float angle)
{
    float d[4] = {0.0f, 0.0f, 0.0f, 0.0f}, r[4], len;
    int i;
    d[axis] = sinf(angle * 0.5f);
    d[3] = cosf(angle * 0.5f);
    r[0] = q[3] * d[0] + q[0] * d[3] + q[1] * d[2] - q[2] * d[1];
    r[1] = q[3] * d[1] - q[0] * d[2] + q[1] * d[3] + q[2] * d[0];
    r[2] = q[3] * d[2] + q[0] * d[1] - q[1] * d[0] + q[2] * d[3];
    r[3] = q[3] * d[3] - q[0] * d[0] - q[1] * d[1] - q[2] * d[2];
    len = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
    for (i = 0; i < 4; i++) q[i] = r[i] / len;
}

void p2e_world_update(P2eWorld *w, float dt, const P2eInput *input)
{
    const P2eSpin *spins = (const P2eSpin *)scene_array(w->scene, w->scene->spin_offset);
    uint32_t i;
    int axis;
    (void)input; /* no input-driven components in format version 1 */
    for (i = 0; i < w->scene->spin_count; i++) {
        for (axis = 0; axis < 3; axis++) {
            const float speed = spins[i].radians_per_second[axis];
            if (speed != 0.0f) rotate(w->entities[spins[i].entity].rotation, axis, speed * dt);
        }
    }
    update_transforms(w);
}

void p2e_world_draw(const P2eWorld *w, const P2eRenderer *r)
{
    const P2eSceneHeader *s = w->scene;
    const P2eCamera *cameras = (const P2eCamera *)scene_array(s, s->camera_offset);
    const P2eMeshInstance *meshes = (const P2eMeshInstance *)scene_array(s, s->mesh_offset);
    const P2eSprite *sprites = (const P2eSprite *)scene_array(s, s->sprite_offset);
    P2eMat4 view;
    uint32_t i;
    for (i = 0; i < s->camera_count; i++) {
        const P2eCamera *c = &cameras[i];
        if (!w->visible[c->entity] || !p2e_mat4_inverse_affine(&view, &w->matrices[c->entity])) continue;
        r->set_camera(r->ctx, &view, c->fov_y, c->near_z, c->far_z);
        for (i = 0; i < s->mesh_count; i++) {
            if (w->visible[meshes[i].entity])
                r->draw_mesh(r->ctx, meshes[i].mesh, meshes[i].texture, &w->matrices[meshes[i].entity], meshes[i].color);
        }
        break;
    }
    for (i = 0; i < s->sprite_count; i++) {
        if (w->visible[sprites[i].entity]) r->draw_sprite(r->ctx, &sprites[i]);
    }
}
