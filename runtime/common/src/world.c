#include <math.h>
#include <string.h>
#include "internal.h"

#define JUMP_GRACE 0.1f /* seconds a jump stays possible after leaving a ledge, or queued before landing */
#define COLLISION_STEP 4.0f
#define EDGE 0.01f

#define MAX_BLENDED 64 /* blended meshes sorted per frame; later ones are not sorted */
#define NO_INSTANCE 0xFFFFu

static const P2ePlayer *player_of(const P2eWorld *w)
{
    return p2e_count(w->scene, P2E_SEC_PLAYER) ? (const P2ePlayer *)p2e_section(w->scene, P2E_SEC_PLAYER) : NULL;
}

static const P2eFpsPlayer *fps_of(const P2eWorld *w)
{
    return p2e_count(w->scene, P2E_SEC_FPS_PLAYER) ? (const P2eFpsPlayer *)p2e_section(w->scene, P2E_SEC_FPS_PLAYER) : NULL;
}

static size_t cache_memory(const P2eSceneHeader *s)
{
    const size_t n = s->section[P2E_SEC_ENTITY].count, m = s->section[P2E_SEC_MESH].count,
                 c = s->section[P2E_SEC_CLUSTER].count;
    return P2E_ROUND_UP(n * sizeof(P2eEntity)) + P2E_ROUND_UP(n) + P2E_ROUND_UP(n * sizeof(uint16_t)) +
           2u * P2E_ROUND_UP(m * 4u * sizeof(float)) + P2E_ROUND_UP(m * sizeof(uint16_t)) +
           P2E_ROUND_UP(c * 6u * sizeof(float));
}

size_t p2e_world_memory(const P2ePak *pak, uint32_t scene_entry)
{
    const P2eSceneHeader *s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    const size_t n = s->section[P2E_SEC_ENTITY].count;
    return P2E_ROUND_UP(n * sizeof(P2eEntity)) + P2E_ROUND_UP(n * sizeof(P2eMat4)) + P2E_ROUND_UP(n * sizeof(float)) +
           P2E_ROUND_UP(n) + cache_memory(s) + p2e_gameplay_memory(s);
}

size_t p2e_pak_world_memory(const P2ePak *pak)
{
    size_t most = 0;
    uint32_t i;
    for (i = 0; i < pak->header->asset_count; i++) {
        if (pak->entries[i].type == P2E_ASSET_SCENE) {
            const size_t need = p2e_world_memory(pak, i);
            if (need > most) most = need;
        }
    }
    return most;
}

/* Compares bit patterns: cheap, and exact. */
static int same_pose(const P2eEntity *a, const P2eEntity *b)
{
    const uint32_t *x = (const uint32_t *)a, *y = (const uint32_t *)b;
    uint32_t different = 0;
    size_t i;
    for (i = 0; i < sizeof *a / sizeof *x; i++) different |= x[i] ^ y[i];
    return !different;
}

/* Only the rotation of a root entity differs, and its sphere is centred on the
 * axis it turns about: the sphere stays where it was. */
static int sphere_stays(const P2eEntity *now, const P2eEntity *before, const float local[4])
{
    const uint32_t *p = (const uint32_t *)now->position, *q = (const uint32_t *)before->position;
    const uint32_t *s = (const uint32_t *)now->scale, *t = (const uint32_t *)before->scale;
    return now->parent < 0 && before->parent < 0 && local[0] == 0.0f && local[1] == 0.0f && local[2] == 0.0f &&
           !((p[0] ^ q[0]) | (p[1] ^ q[1]) | (p[2] ^ q[2]) | (s[0] ^ t[0]) | (s[1] ^ t[1]) | (s[2] ^ t[2]));
}

/* The instance's bounding sphere under its entity's transform. */
static void place_bounds(P2eWorld *w, uint32_t instance, uint32_t entity)
{
    const float *m = w->matrices[entity].m, *local = w->local_spheres + 4u * instance;
    float *sphere = w->spheres + 4u * instance, scale = 0.0f;
    int k;
    for (k = 0; k < 3; k++) {
        const float squared = m[k * 4] * m[k * 4] + m[k * 4 + 1] * m[k * 4 + 1] + m[k * 4 + 2] * m[k * 4 + 2];
        if (squared > scale) scale = squared;
        sphere[k] = m[k] * local[0] + m[4 + k] * local[1] + m[8 + k] * local[2] + m[12 + k];
    }
    sphere[3] = local[3] * sqrtf(scale);
    if (p2e_count(w->scene, P2E_SEC_CLUSTER)) {
        float *box = w->cluster_boxes + 6u * w->cluster_of[instance];
        for (k = 0; k < 3; k++) {
            if (sphere[k] - sphere[3] < box[k]) box[k] = sphere[k] - sphere[3];
            if (sphere[k] + sphere[3] > box[3 + k]) box[3 + k] = sphere[k] + sphere[3];
        }
    }
}

void p2e_update_transforms(P2eWorld *w)
{
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_ENTITY); i++) { /* parents precede children */
        const P2eEntity *e = &w->entities[i];
        int place;
        w->moved[i] = (uint8_t)(!same_pose(e, &w->posed[i]) || (e->parent >= 0 && w->moved[e->parent]));
        if (!w->moved[i]) continue;
        place = w->instance_of[i] != NO_INSTANCE &&
                          !sphere_stays(e, &w->posed[i], w->local_spheres + 4u * w->instance_of[i]);
        w->posed[i] = *e;
        p2e_mat4_from_trs(&w->matrices[i], e->position, e->rotation, e->scale);
        w->visible[i] = (uint8_t)((e->flags & P2E_ENTITY_ENABLED) != 0);
        if (e->parent >= 0) {
            p2e_mat4_mul(&w->matrices[i], &w->matrices[e->parent], &w->matrices[i]);
            w->visible[i] &= w->visible[e->parent];
        }
        if (place) place_bounds(w, w->instance_of[i], i);
    }
}

/* A sphere that holds the instance's mesh and every coarser level of it. */
static void local_bounds(const P2eWorld *w, const P2eMeshInstance *mesh, float out[4])
{
    const P2eMeshHeader *h = (const P2eMeshHeader *)p2e_pak_blob(w->pak, mesh->mesh);
    const P2eLod *lod = mesh->lod == P2E_NONE ? NULL : (const P2eLod *)p2e_section(w->scene, P2E_SEC_LOD) + mesh->lod;
    uint32_t i;
    memcpy(out, h->bounds_center, 3 * sizeof(float));
    out[3] = h->bounds_radius;
    for (i = 0; lod && i < P2E_LOD_LEVELS; i++) {
        const P2eMeshHeader *other;
        float d[3], reach;
        int k;
        if (lod->mesh[i] == P2E_NONE) continue;
        other = (const P2eMeshHeader *)p2e_pak_blob(w->pak, lod->mesh[i]);
        for (k = 0; k < 3; k++) d[k] = other->bounds_center[k] - out[k];
        reach = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + other->bounds_radius;
        if (reach > out[3]) out[3] = reach;
    }
    { /* a centre off by rounding only goes into the radius */
        const float off = out[0] * out[0] + out[1] * out[1] + out[2] * out[2];
        if (off <= 1e-8f * out[3] * out[3]) {
            out[3] += sqrtf(off);
            out[0] = out[1] = out[2] = 0.0f;
        }
    }
}

static void init_bounds(P2eWorld *w)
{
    const P2eSceneHeader *s = w->scene;
    const P2eMeshInstance *meshes = (const P2eMeshInstance *)p2e_section(s, P2E_SEC_MESH);
    const P2eCluster *clusters = (const P2eCluster *)p2e_section(s, P2E_SEC_CLUSTER);
    uint32_t c, i;
    memset(w->instance_of, 0xFF, p2e_count(s, P2E_SEC_ENTITY) * sizeof(uint16_t));
    for (c = 0; c < p2e_count(s, P2E_SEC_CLUSTER); c++) {
        float *box = w->cluster_boxes + 6u * c;
        for (i = 0; i < 3; i++) box[i] = 3.0e38f, box[3 + i] = -3.0e38f;
        for (i = clusters[c].first; i < clusters[c].first + clusters[c].count; i++) w->cluster_of[i] = (uint16_t)c;
    }
    for (i = 0; i < p2e_count(s, P2E_SEC_MESH); i++) {
        w->instance_of[meshes[i].entity] = (uint16_t)i;
        local_bounds(w, &meshes[i], w->local_spheres + 4u * i);
    }
}

static void update_camera(P2eWorld *w)
{
    static const float view[2] = {P2E_CANVAS_WIDTH, P2E_CANVAS_HEIGHT};
    const P2eSceneHeader *s = w->scene;
    int k;
    w->camera[0] = w->camera[1] = 0.0f;
    if (s->camera_follow < 0) return;
    for (k = 0; k < 2; k++) {
        float at = w->matrices[s->camera_follow].m[12 + k] - view[k] * 0.5f;
        const float lo = s->camera_bounds[k], hi = s->camera_bounds[k + 2];
        if (hi > lo) at = hi - lo <= view[k] ? lo : p2e_clamp(at, lo, hi - view[k]);
        w->camera[k] = floorf(at + 0.5f); /* whole pixels, so tiles do not shimmer */
    }
}

P2eResult p2e_world_init(P2eWorld *w, const P2ePak *pak, uint32_t scene_entry, void *arena, size_t arena_size)
{
    uint8_t *at = (uint8_t *)arena;
    const P2eSceneHeader *s;
    const P2eTrigger *triggers;
    const P2ePlayer *player;
    size_t n;
    uint32_t i;
    if (scene_entry >= pak->header->asset_count || pak->entries[scene_entry].type != P2E_ASSET_SCENE) return P2E_ERR_FORMAT;
    if (!arena || (uintptr_t)arena % P2E_ALIGN) return P2E_ERR_ALIGNMENT;
    {
        uint32_t offset, size;
        p2e_pak_scene_group(pak, scene_entry, &offset, &size);
        if (size && pak->size < (size_t)offset + size && (!pak->group || pak->group_offset != offset)) return P2E_ERR_NOT_LOADED;
    }
    if (arena_size < p2e_world_memory(pak, scene_entry)) return P2E_ERR_MEMORY;
    s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    n = s->section[P2E_SEC_ENTITY].count;
    memset(w, 0, sizeof *w);
    w->pak = pak;
    w->scene = s;
    w->scene_entry = scene_entry;
    w->next_scene = P2E_NONE;
    w->previous_buttons = ~0u; /* a button held through a scene change is not a new press */
    w->entities = (P2eEntity *)at;
    at += P2E_ROUND_UP(n * sizeof(P2eEntity));
    w->matrices = (P2eMat4 *)at;
    at += P2E_ROUND_UP(n * sizeof(P2eMat4));
    w->activated = (float *)at;
    at += P2E_ROUND_UP(n * sizeof(float));
    w->visible = at;
    at += P2E_ROUND_UP(n);
    w->posed = (P2eEntity *)at;
    at += P2E_ROUND_UP(n * sizeof(P2eEntity));
    w->moved = at;
    at += P2E_ROUND_UP(n);
    w->instance_of = (uint16_t *)at;
    at += P2E_ROUND_UP(n * sizeof(uint16_t));
    w->local_spheres = (float *)at;
    at += P2E_ROUND_UP(p2e_count(s, P2E_SEC_MESH) * 4u * sizeof(float));
    w->spheres = (float *)at;
    at += P2E_ROUND_UP(p2e_count(s, P2E_SEC_MESH) * 4u * sizeof(float));
    w->cluster_of = (uint16_t *)at;
    at += P2E_ROUND_UP(p2e_count(s, P2E_SEC_MESH) * sizeof(uint16_t));
    w->cluster_boxes = (float *)at;
    at += P2E_ROUND_UP(p2e_count(s, P2E_SEC_CLUSTER) * 6u * sizeof(float));
    p2e_gameplay_init(w, at);
    memset(w->posed, 0xFF, n * sizeof(P2eEntity)); /* everything is computed once */
    init_bounds(w);
    for (i = 0; i < n; i++) w->activated[i] = -1.0f;
    w->view_size[0] = P2E_CANVAS_WIDTH;
    w->view_size[1] = P2E_CANVAS_HEIGHT;
    memcpy(w->entities, p2e_section(s, P2E_SEC_ENTITY), n * sizeof(P2eEntity));
    triggers = (const P2eTrigger *)p2e_section(s, P2E_SEC_TRIGGER);
    for (i = 0; i < p2e_count(s, P2E_SEC_TRIGGER); i++)
        if (triggers[i].kind == P2E_TRIGGER_COLLECT) w->collectibles++;
    player = player_of(w);
    if (player) {
        w->player.spawn[0] = w->entities[player->entity].position[0];
        w->player.spawn[1] = w->entities[player->entity].position[1];
    }
    p2e_update_transforms(w);
    if (fps_of(w)) p2e_fps_init(w, fps_of(w));
    update_camera(w);
    return P2E_OK;
}

void p2e_quat_mul(float out[4], const float a[4], const float b[4])
{
    float r[4], len;
    int i;
    r[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    r[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    r[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    r[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    len = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
    for (i = 0; i < 4; i++) out[i] = r[i] / len;
}

static void rotate_by(float q[4], int axis, float sine, float cosine)
{
    float d[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    d[axis] = sine;
    d[3] = cosine;
    p2e_quat_mul(q, q, d);
}

void p2e_rotate_quat(float q[4], int axis, float angle)
{
    rotate_by(q, axis, sinf(angle * 0.5f), cosf(angle * 0.5f));
}

/* Extent of the tiles with any of `mask` that overlap the box. A one-way tile
 * counts only if the box was entirely above it before this move. */
typedef struct Hit {
    float left, top, right, bottom;
} Hit;

static int overlap_tiles(const P2eWorld *w, const float box[4], uint32_t mask, float previous_bottom, Hit *hit)
{
    const P2eTilemap *maps = (const P2eTilemap *)p2e_section(w->scene, P2E_SEC_TILEMAP);
    uint32_t m;
    int found = 0;
    for (m = 0; m < p2e_count(w->scene, P2E_SEC_TILEMAP); m++) {
        const uint8_t *blob = (const uint8_t *)p2e_pak_blob(w->pak, maps[m].tilemap);
        const P2eTilemapHeader *t = (const P2eTilemapHeader *)blob;
        const uint16_t *cells = (const uint16_t *)(blob + t->cell_offset);
        const uint8_t *flags = blob + t->flag_offset;
        const float ox = w->matrices[maps[m].entity].m[12], oy = w->matrices[maps[m].entity].m[13];
        const float tw = (float)t->tile_width, th = (float)t->tile_height;
        float x0 = floorf((box[0] - ox + EDGE) / tw), x1 = floorf((box[2] - ox - EDGE) / tw);
        float y0 = floorf((box[1] - oy + EDGE) / th), y1 = floorf((box[3] - oy - EDGE) / th);
        int x, y;
        if (!w->visible[maps[m].entity] || x1 < 0.0f || y1 < 0.0f || x0 >= (float)t->width || y0 >= (float)t->height) continue;
        x0 = p2e_clamp(x0, 0.0f, (float)(t->width - 1u));
        x1 = p2e_clamp(x1, 0.0f, (float)(t->width - 1u));
        y0 = p2e_clamp(y0, 0.0f, (float)(t->height - 1u));
        y1 = p2e_clamp(y1, 0.0f, (float)(t->height - 1u));
        for (y = (int)y0; y <= (int)y1; y++) {
            for (x = (int)x0; x <= (int)x1; x++) {
                const uint32_t id = cells[(uint32_t)y * t->width + (uint32_t)x];
                const float left = ox + (float)x * tw, top = oy + (float)y * th;
                uint32_t f;
                if (!id) continue;
                f = flags[id - 1u] & mask;
                if (!(f & ~P2E_TILE_PLATFORM) && !((f & P2E_TILE_PLATFORM) && previous_bottom <= top + EDGE)) continue;
                if (!found || left < hit->left) hit->left = left;
                if (!found || top < hit->top) hit->top = top;
                if (!found || left + tw > hit->right) hit->right = left + tw;
                if (!found || top + th > hit->bottom) hit->bottom = top + th;
                found = 1;
            }
        }
    }
    return found;
}

static void body_box(const P2ePlayer *p, const float position[3], float box[4])
{
    box[0] = position[0] - p->half_width;
    box[1] = position[1] - p->half_height;
    box[2] = position[0] + p->half_width;
    box[3] = position[1] + p->half_height;
}

/* Moves one axis at a time in small steps, so no tile can be skipped. */
static void move_body(P2eWorld *w, const P2ePlayer *p, float dx, float dy)
{
    float *position = w->entities[p->entity].position;
    const float longest = fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy);
    int steps = (int)(longest / COLLISION_STEP) + 1, i;
    float box[4];
    Hit hit;
    if (steps > 32) steps = 32;
    dx /= (float)steps;
    dy /= (float)steps;
    w->player.grounded = 0;
    for (i = 0; i < steps; i++) {
        if (dx != 0.0f) {
            position[0] += dx;
            body_box(p, position, box);
            /* One-way tiles never block sideways. */
            if (overlap_tiles(w, box, P2E_TILE_SOLID, 1e30f, &hit)) {
                position[0] = dx > 0.0f ? hit.left - p->half_width : hit.right + p->half_width;
                w->player.velocity[0] = 0.0f;
                dx = 0.0f;
            }
        }
        if (dy != 0.0f) {
            const float before = position[1] + p->half_height;
            position[1] += dy;
            body_box(p, position, box);
            if (overlap_tiles(w, box, dy > 0.0f ? P2E_TILE_SOLID | P2E_TILE_PLATFORM : P2E_TILE_SOLID,
                              dy > 0.0f ? before : 1e30f, &hit)) {
                if (dy > 0.0f) {
                    position[1] = hit.top - p->half_height;
                    w->player.grounded = 1;
                } else {
                    position[1] = hit.bottom + p->half_height;
                }
                w->player.velocity[1] = 0.0f;
                dy = 0.0f;
            }
        }
    }
}

static void respawn(P2eWorld *w, const P2ePlayer *p)
{
    float *position = w->entities[p->entity].position;
    position[0] = w->player.spawn[0];
    position[1] = w->player.spawn[1];
    w->player.velocity[0] = w->player.velocity[1] = 0.0f;
    w->player.coyote = w->player.jump_buffer = 0.0f;
    p2e_play_sound(w, p->hurt_sound);
}

static void update_player(P2eWorld *w, const P2ePlayer *p, float dt, const P2eInput *input)
{
    P2ePlayerState *s = &w->player;
    const uint32_t held = input->buttons, pressed = held & ~w->previous_buttons;
    float ax = input->left_x, ay = input->left_y, box[4];
    const float *bounds = w->scene->camera_bounds;
    float *position = w->entities[p->entity].position;
    uint32_t clip;
    Hit hit;
    if (held & P2E_PAD_LEFT) ax = -1.0f;
    if (held & P2E_PAD_RIGHT) ax = 1.0f;
    if (held & P2E_PAD_UP) ay = -1.0f;
    if (held & P2E_PAD_DOWN) ay = 1.0f;
    ax = p2e_clamp(ax, -1.0f, 1.0f);
    ay = p2e_clamp(ay, -1.0f, 1.0f);
    s->velocity[0] = ax * p->move_speed;
    if (p->flags & P2E_PLAYER_TOPDOWN) {
        s->velocity[1] = ay * p->move_speed;
    } else {
        s->jump_buffer = (pressed & P2E_PAD_CROSS) ? JUMP_GRACE : s->jump_buffer - dt;
        s->coyote = s->grounded ? JUMP_GRACE : s->coyote - dt;
        if (s->jump_buffer > 0.0f && s->coyote > 0.0f) {
            s->velocity[1] = -p->jump_speed;
            s->jump_buffer = s->coyote = 0.0f;
            p2e_play_sound(w, p->jump_sound);
        }
        /* Releasing the button early makes a shorter jump. */
        if (!(held & P2E_PAD_CROSS) && s->velocity[1] < -0.4f * p->jump_speed) s->velocity[1] = -0.4f * p->jump_speed;
        s->velocity[1] += p->gravity * dt;
        if (s->velocity[1] > p->max_fall) s->velocity[1] = p->max_fall;
    }
    move_body(w, p, s->velocity[0] * dt, s->velocity[1] * dt);

    if (bounds[2] > bounds[0]) position[0] = p2e_clamp(position[0], bounds[0] + p->half_width, bounds[2] - p->half_width);
    body_box(p, position, box);
    if (overlap_tiles(w, box, P2E_TILE_HAZARD, -1e30f, &hit) || (bounds[3] > bounds[1] && box[1] > bounds[3] + 64.0f))
        respawn(w, p);

    if (s->velocity[0] < 0.0f) s->facing_left = 1;
    if (s->velocity[0] > 0.0f) s->facing_left = 0;
    if (!(p->flags & P2E_PLAYER_TOPDOWN) && !s->grounded) clip = s->velocity[1] < 0.0f ? P2E_CLIP_JUMP : P2E_CLIP_FALL;
    else clip = s->velocity[0] != 0.0f || ((p->flags & P2E_PLAYER_TOPDOWN) && s->velocity[1] != 0.0f) ? P2E_CLIP_RUN : P2E_CLIP_IDLE;
    s->animation_time = clip == s->clip ? s->animation_time + dt : 0.0f;
    s->clip = clip;
}

uint32_t p2e_player(const P2eWorld *w)
{
    const P2ePlayer *p = player_of(w);
    const P2eFpsPlayer *f = fps_of(w);
    return p ? p->entity : f ? f->entity : P2E_NONE;
}

void p2e_hurt_player(P2eWorld *w)
{
    if (player_of(w)) respawn(w, player_of(w));
    else if (fps_of(w)) p2e_fps_respawn(w, fps_of(w));
}

void p2e_checkpoint(P2eWorld *w)
{
    const uint32_t entity = p2e_player(w);
    const float *position;
    if (entity == P2E_NONE) return;
    position = w->entities[entity].position;
    w->player.spawn[0] = position[0];
    w->player.spawn[1] = position[1];
    memcpy(w->player.spawn3, position, sizeof w->player.spawn3);
    w->player.spawn_yaw = w->player.yaw;
}

static int inside_trigger(const P2eWorld *w, const P2eTrigger *t)
{
    const P2ePlayer *p = player_of(w);
    const P2eFpsPlayer *f = fps_of(w);
    const float *at = w->matrices[t->entity].m + 12;
    if (p) {
        const float *position = w->entities[p->entity].position;
        return fabsf(position[0] - at[0]) < p->half_width + t->half[0] && fabsf(position[1] - at[1]) < p->half_height + t->half[1];
    } else {
        const float *position = w->entities[f->entity].position;
        const float feet = position[1] - f->eye_height;
        return fabsf(position[0] - at[0]) < f->radius + t->half[0] && fabsf(position[2] - at[2]) < f->radius + t->half[2] &&
               feet < at[1] + t->half[1] && feet + f->height > at[1] - t->half[1];
    }
}

static void update_triggers(P2eWorld *w, uint32_t pressed)
{
    const P2eTrigger *triggers = (const P2eTrigger *)p2e_section(w->scene, P2E_SEC_TRIGGER);
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_TRIGGER) && w->next_scene == P2E_NONE && w->pending_scene == P2E_NONE; i++) {
        const P2eTrigger *t = &triggers[i];
        int inside;
        if (!w->visible[t->entity]) continue;
        inside = inside_trigger(w, t);
        if (w->clips[t->entity] & P2E_SCRIPTED) p2e_scripts_contact(w, t->entity, inside);
        if (!inside || t->kind == P2E_TRIGGER_SCRIPT || !p2e_enabled(w, t->entity)) continue;
        if ((t->flags & P2E_TRIGGER_USE) && !(pressed & P2E_PAD_SQUARE)) continue;
        if ((t->flags & P2E_TRIGGER_NEEDS_ALL) && w->collected < w->collectibles) continue;
        if (t->kind == P2E_TRIGGER_COLLECT) {
            w->entities[t->entity].flags &= ~P2E_ENTITY_ENABLED;
            w->visible[t->entity] = 0;
            w->collected++;
            p2e_play_sound(w, t->sound);
        } else if (t->kind == P2E_TRIGGER_HAZARD) {
            p2e_play_sound(w, t->sound);
            p2e_hurt_player(w);
        } else if (t->kind == P2E_TRIGGER_SWITCH) {
            if (w->activated[t->target] >= 0.0f) continue; /* once */
            w->activated[t->target] = w->time;
            p2e_play_sound(w, t->sound);
        } else {
            p2e_play_sound(w, t->sound);
            p2e_load_scene(w, t->target);
        }
    }
}

void p2e_world_update(P2eWorld *w, float dt, const P2eInput *input)
{
    const P2eSpin *spins = (const P2eSpin *)p2e_section(w->scene, P2E_SEC_SPIN);
    const P2eMover *movers = (const P2eMover *)p2e_section(w->scene, P2E_SEC_MOVER);
    const P2eEntity *authored = (const P2eEntity *)p2e_section(w->scene, P2E_SEC_ENTITY);
    const P2ePlayer *player = player_of(w);
    const P2eFpsPlayer *fps = fps_of(w);
    const uint32_t pressed = input->buttons & ~w->previous_buttons;
    uint32_t i;
    int axis;
    float last[3] = {0.0f, 0.0f, 0.0f}, sine[3] = {0.0f, 0.0f, 0.0f}, cosine[3] = {1.0f, 1.0f, 1.0f};
    w->input = *input;
    if (w->game && w->game->save_cooldown > 0.0f) w->game->save_cooldown -= dt;
    if (w->next_scene != P2E_NONE) return; /* waiting for the platform to switch */
    if (w->pending_scene != P2E_NONE) { /* fading out: gameplay is frozen */
        w->fade = p2e_clamp(w->fade + dt / w->scene->fade_seconds, 0.0f, 1.0f);
        if (w->fade >= 1.0f) w->next_scene = w->pending_scene;
        w->previous_buttons = input->buttons;
        return;
    }
    if (w->fade > 0.0f) w->fade = p2e_clamp(w->fade - dt / w->scene->fade_seconds, 0.0f, 1.0f);
    w->time += dt;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SPIN); i++) {
        for (axis = 0; axis < 3; axis++) {
            const float speed = spins[i].radians_per_second[axis];
            if (speed == 0.0f) continue;
            if (speed != last[axis]) { /* runs of equal spins share the trigonometry */
                last[axis] = speed;
                sine[axis] = sinf(speed * dt * 0.5f);
                cosine[axis] = cosf(speed * dt * 0.5f);
            }
            rotate_by(w->entities[spins[i].entity].rotation, axis, sine[axis], cosine[axis]);
        }
    }
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_MOVER); i++) {
        const uint32_t e = movers[i].entity;
        float k;
        if (movers[i].flags & P2E_MOVER_TRIGGERED) {
            k = w->activated[e] < 0.0f ? 0.0f : p2e_clamp((w->time - w->activated[e]) / movers[i].period, 0.0f, 1.0f);
        } else {
            float phase = w->time / movers[i].period;
            phase -= floorf(phase);
            k = phase < 0.5f ? phase * 2.0f : 2.0f - phase * 2.0f;
        }
        for (axis = 0; axis < 3; axis++) w->entities[e].position[axis] = authored[e].position[axis] + movers[i].offset[axis] * k;
    }
    p2e_animate(w, dt);
    p2e_update_transforms(w); /* tile, collider and trigger tests read world positions */
    p2e_scripts_start(w);
    if ((player && w->visible[player->entity]) || (fps && w->visible[fps->entity])) {
        if (player) update_player(w, player, dt, input);
        else p2e_fps_update(w, fps, dt, input);
        p2e_update_transforms(w);
        update_triggers(w, pressed);
        p2e_update_transforms(w); /* a trigger may have moved the player */
    }
    if (p2e_count(w->scene, P2E_SEC_SCRIPT)) {
        p2e_scripts_update(w, dt);
        p2e_update_transforms(w);
    }
    update_camera(w);
    w->previous_buttons = input->buttons;
}

/* 2D batching: quads that share a texture and tint go out together. */
typedef struct Batch {
    const P2eRenderer *renderer;
    uint32_t texture, count;
    float width, height; /* clip size */
    const uint8_t *color;
    P2eQuad quads[P2E_MAX_QUADS_PER_DRAW];
} Batch;

static void flush(Batch *b)
{
    if (b->count) b->renderer->draw_quads(b->renderer->ctx, b->texture, b->quads, b->count, b->color);
    b->count = 0;
}

static void begin(Batch *b, uint32_t texture, const uint8_t *color)
{
    if (b->count && (texture != b->texture || memcmp(color, b->color, 4) != 0)) flush(b);
    b->texture = texture;
    b->color = color;
}

/* Clips to the view, moving the texture coordinates with the edges. */
static void quad(Batch *b, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1)
{
    const float width = b->width, height = b->height;
    P2eQuad *q;
    float du, dv;
    if (!(x1 > 0.0f && y1 > 0.0f && x0 < width && y0 < height && x1 > x0 && y1 > y0)) return;
    du = (u1 - u0) / (x1 - x0);
    dv = (v1 - v0) / (y1 - y0);
    if (x0 < 0.0f) { u0 -= x0 * du; x0 = 0.0f; }
    if (y0 < 0.0f) { v0 -= y0 * dv; y0 = 0.0f; }
    if (x1 > width) { u1 -= (x1 - width) * du; x1 = width; }
    if (y1 > height) { v1 -= (y1 - height) * dv; y1 = height; }
    if (b->count == P2E_MAX_QUADS_PER_DRAW) flush(b);
    q = &b->quads[b->count++];
    q->x0 = x0; q->y0 = y0; q->x1 = x1; q->y1 = y1;
    q->u0 = u0; q->v0 = v0; q->u1 = u1; q->v1 = v1;
}

static void draw_sprite_item(const P2eWorld *w, Batch *b, const P2eSprite *s)
{
    const P2ePlayer *player = player_of(w);
    const int is_player = player && player->entity == s->entity;
    const float *m = w->matrices[s->entity].m;
    float cx = m[12], cy = m[13], uv[4], width, height, rotation;
    float ax = m[0], ay = m[1];
    const int mirrored = m[0] * m[5] - m[1] * m[4] < 0.0f;
    if (!w->visible[s->entity]) return;
    memcpy(uv, s->uv, sizeof uv);
    if (s->animator != P2E_NONE) {
        const P2eAnimator *a = (const P2eAnimator *)p2e_section(w->scene, P2E_SEC_ANIMATOR) + s->animator;
        const uint32_t forced = w->clips[s->entity] & ~P2E_SCRIPTED;
        uint32_t clip = forced ? forced - 1u : is_player ? w->player.clip : (uint32_t)P2E_CLIP_IDLE;
        const float time = is_player ? w->player.animation_time : w->time;
        uint32_t frame;
        if (!a->count[clip]) clip = P2E_CLIP_IDLE;
        frame = a->first[clip] + (uint32_t)(time * a->fps) % a->count[clip];
        uv[0] = (float)(frame % a->columns) / (float)a->columns;
        uv[1] = (float)(frame / a->columns) / (float)a->rows;
        uv[2] = uv[0] + 1.0f / (float)a->columns;
        uv[3] = uv[1] + 1.0f / (float)a->rows;
        if (s->texture != P2E_NONE) { /* keep bilinear filtering inside the frame */
            const P2eTextureHeader *t = (const P2eTextureHeader *)p2e_pak_blob(w->pak, s->texture);
            uv[0] += 0.5f / (float)t->width;
            uv[1] += 0.5f / (float)t->height;
            uv[2] -= 0.5f / (float)t->width;
            uv[3] -= 0.5f / (float)t->height;
        }
    }
    if (mirrored) { /* a negative scale: flip the image, keep the rotation */
        ax = -ax;
        ay = -ay;
    }
    if (mirrored != (is_player && w->player.facing_left)) {
        const float u = uv[0];
        uv[0] = uv[2];
        uv[2] = u;
    }
    if (!(s->flags & P2E_SCREEN_SPACE)) {
        cx -= w->camera[0];
        cy -= w->camera[1];
    } else {
        cx += w->screen_origin[0];
        cy += w->screen_origin[1];
    }
    width = s->size[0] * sqrtf(m[0] * m[0] + m[1] * m[1]);
    height = s->size[1] * sqrtf(m[4] * m[4] + m[5] * m[5]);
    rotation = atan2f(ay, ax);
    if (fabsf(rotation) < 0.001f) {
        begin(b, s->texture, s->color);
        quad(b, cx - width * 0.5f, cy - height * 0.5f, cx + width * 0.5f, cy + height * 0.5f, uv[0], uv[1], uv[2], uv[3]);
    } else {
        P2eSpriteDraw d;
        flush(b);
        d.texture = s->texture;
        d.center[0] = cx;
        d.center[1] = cy;
        d.size[0] = width;
        d.size[1] = height;
        d.rotation = rotation;
        memcpy(d.uv, uv, sizeof uv);
        memcpy(d.color, s->color, 4);
        b->renderer->draw_sprite(b->renderer->ctx, &d);
    }
}

static void draw_tilemap_item(const P2eWorld *w, Batch *b, const P2eTilemap *map)
{
    const uint8_t *blob = (const uint8_t *)p2e_pak_blob(w->pak, map->tilemap);
    const P2eTilemapHeader *t = (const P2eTilemapHeader *)blob;
    const P2eTextureHeader *texture = (const P2eTextureHeader *)p2e_pak_blob(w->pak, map->texture);
    const uint16_t *cells = (const uint16_t *)(blob + t->cell_offset);
    const float tw = (float)t->tile_width, th = (float)t->tile_height;
    const float ox = w->matrices[map->entity].m[12] - w->camera[0], oy = w->matrices[map->entity].m[13] - w->camera[1];
    const float inset_u = 0.5f / (float)texture->width, inset_v = 0.5f / (float)texture->height;
    float x0, x1, y0, y1;
    int x, y;
    if (!w->visible[map->entity]) return;
    x0 = floorf(-ox / tw);
    y0 = floorf(-oy / th);
    x1 = floorf((w->view_size[0] - ox) / tw);
    y1 = floorf((w->view_size[1] - oy) / th);
    if (x1 < 0.0f || y1 < 0.0f || x0 >= (float)t->width || y0 >= (float)t->height) return;
    x0 = p2e_clamp(x0, 0.0f, (float)(t->width - 1u));
    y0 = p2e_clamp(y0, 0.0f, (float)(t->height - 1u));
    x1 = p2e_clamp(x1, 0.0f, (float)(t->width - 1u));
    y1 = p2e_clamp(y1, 0.0f, (float)(t->height - 1u));
    begin(b, map->texture, map->color);
    for (y = (int)y0; y <= (int)y1; y++) {
        for (x = (int)x0; x <= (int)x1; x++) {
            const uint32_t id = cells[(uint32_t)y * t->width + (uint32_t)x];
            float u, v, left, top;
            if (!id) continue;
            u = (float)((id - 1u) % t->columns) / (float)t->columns;
            v = (float)((id - 1u) / t->columns) / (float)t->rows;
            left = ox + (float)x * tw;
            top = oy + (float)y * th;
            quad(b, left, top, left + tw, top + th, u + inset_u, v + inset_v, u + 1.0f / (float)t->columns - inset_u,
                 v + 1.0f / (float)t->rows - inset_v);
        }
    }
}

/* Writes `value` in decimal; returns the number of characters. */
static int number(char *out, uint32_t value)
{
    char reversed[10];
    int n = 0, i;
    do {
        reversed[n++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value);
    for (i = 0; i < n; i++) out[i] = reversed[n - 1 - i];
    return n;
}

static void draw_text_item(const P2eWorld *w, Batch *b, const P2eText *t)
{
    const P2eTextureHeader *font = (const P2eTextureHeader *)p2e_pak_blob(w->pak, t->texture);
    float x = w->matrices[t->entity].m[12], y = w->matrices[t->entity].m[13];
    char line[P2E_TEXT_CAPACITY * 4];
    const float inset_u = 0.5f / (float)font->width, inset_v = 0.5f / (float)font->height;
    int n = 0, i;
    if (!w->visible[t->entity]) return;
    for (i = 0; t->text[i] && n + 11 < (int)sizeof line; i++) {
        if (t->text[i] == '{' && (t->text[i + 1] == 'c' || t->text[i + 1] == 't') && t->text[i + 2] == '}') {
            n += number(line + n, t->text[i + 1] == 'c' ? w->collected : w->collectibles);
            i += 2;
        } else if (t->text[i] == '{' && t->text[i + 1] == 'v' && t->text[i + 2] >= '0' && t->text[i + 2] <= '9' &&
                   (t->text[i + 3] == '}' || (t->text[i + 3] >= '0' && t->text[i + 3] <= '9' && t->text[i + 4] == '}'))) {
            const int two = t->text[i + 3] != '}';
            const int32_t value = p2e_var(w, (uint32_t)(two ? (t->text[i + 2] - '0') * 10 + t->text[i + 3] - '0'
                                                            : t->text[i + 2] - '0'));
            if (value < 0) line[n++] = '-';
            n += number(line + n, value < 0 ? 0u - (uint32_t)value : (uint32_t)value);
            i += two ? 4 : 3;
        } else {
            line[n++] = t->text[i];
        }
    }
    if (!(t->flags & P2E_SCREEN_SPACE)) {
        x -= w->camera[0];
        y -= w->camera[1];
    } else {
        x += w->screen_origin[0];
        y += w->screen_origin[1];
    }
    x = floorf(x + 0.5f);
    y = floorf(y + 0.5f);
    begin(b, t->texture, t->color);
    for (i = 0; i < n; i++, x += t->glyph_size) {
        int c = (unsigned char)line[i];
        float u, v;
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c == ' ') continue;
        if (c < 32 || c > 95) c = '?';
        u = (float)((c - 32) % 16) / 16.0f;
        v = (float)((c - 32) / 16) / 4.0f;
        quad(b, x, y, x + t->glyph_size, y + t->glyph_size, u + inset_u, v + inset_v, u + 1.0f / 16.0f - inset_u,
             v + 0.25f - inset_v);
    }
}

const P2eEnvironment *p2e_scene_environment(const P2eSceneHeader *s)
{
    static const P2eEnvironment plain = {{1.0f, 1.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 0.0f, 0.0f, {0, 0, 0, 255}};
    return p2e_count(s, P2E_SEC_ENVIRONMENT) ? (const P2eEnvironment *)p2e_section(s, P2E_SEC_ENVIRONMENT) : &plain;
}

/* What a view needs for sphere tests, computed once. */
typedef struct Frustum {
    const float *v;
    float tan_x, tan_y, k_x, k_y, near_z, far_z;
} Frustum;

enum { OUTSIDE, CROSSING, INSIDE };

/* The sphere against the six planes of the view, in view space. */
static int classify(const Frustum *f, const float sphere[4])
{
    const float *v = f->v, radius = sphere[3];
    const float depth = -(v[2] * sphere[0] + v[6] * sphere[1] + v[10] * sphere[2] + v[14]);
    float x, y;
    if (depth + radius < f->near_z || depth - radius > f->far_z) return OUTSIDE;
    x = fabsf(v[0] * sphere[0] + v[4] * sphere[1] + v[8] * sphere[2] + v[12]) - depth * f->tan_x;
    if (x > radius * f->k_x) return OUTSIDE;
    y = fabsf(v[1] * sphere[0] + v[5] * sphere[1] + v[9] * sphere[2] + v[13]) - depth * f->tan_y;
    if (y > radius * f->k_y) return OUTSIDE;
    return depth - radius >= f->near_z && depth + radius <= f->far_z && x <= -radius * f->k_x && y <= -radius * f->k_y
               ? INSIDE
               : CROSSING;
}

/* Squared distance of a point from the camera. */
static float distance_squared(const float *v, const float at[3])
{
    float sum = 0.0f;
    int k;
    for (k = 0; k < 3; k++) {
        const float c = v[k] * at[0] + v[4 + k] * at[1] + v[8 + k] * at[2] + v[12 + k];
        sum += c * c;
    }
    return sum;
}

/* The mesh to draw at the instance's distance, or P2E_NONE beyond its range. */
static uint32_t level_of(const P2eWorld *w, const P2eMeshInstance *m, const float *sphere, const float *v)
{
    const P2eLod *lod;
    uint32_t mesh = m->mesh, i;
    float d;
    if (m->lod == P2E_NONE) return mesh;
    lod = (const P2eLod *)p2e_section(w->scene, P2E_SEC_LOD) + m->lod;
    d = distance_squared(v, sphere);
    if (lod->cull_distance > 0.0f && d > lod->cull_distance * lod->cull_distance) return P2E_NONE;
    for (i = 0; i < P2E_LOD_LEVELS; i++)
        if (lod->mesh[i] != P2E_NONE && d >= lod->distance[i] * lod->distance[i]) mesh = lod->mesh[i];
    return mesh;
}

typedef struct MeshPass {
    const P2eWorld *w;
    const P2eRenderer *r;
    Frustum frustum;
    uint32_t culled, count;
    uint32_t blended[MAX_BLENDED], blended_mesh[MAX_BLENDED];
    float far_first[MAX_BLENDED];
} MeshPass;

static void draw_instance(const MeshPass *p, const P2eMeshInstance *m, uint32_t mesh)
{
    P2eMeshDraw draw;
    draw.mesh = mesh;
    draw.texture = m->texture;
    draw.flags = m->flags;
    draw.world = &p->w->matrices[m->entity];
    draw.color = m->color;
    p->r->draw_mesh(p->r->ctx, &draw);
}

/* Draws the visible opaque instances of [first, end) and collects the blended
 * ones. `known_inside` skips the tests: their cluster is wholly in view. */
static void draw_range(MeshPass *p, uint32_t first, uint32_t end, int known_inside)
{
    const P2eWorld *w = p->w;
    const P2eMeshInstance *meshes = (const P2eMeshInstance *)p2e_section(w->scene, P2E_SEC_MESH);
    const float *v = p->frustum.v;
    uint32_t m, mesh;
    for (m = first; m < end; m++) {
        const float *sphere = w->spheres + 4u * m;
        if (!w->visible[meshes[m].entity]) continue;
        if ((!known_inside && classify(&p->frustum, sphere) == OUTSIDE) ||
            (mesh = level_of(w, &meshes[m], sphere, v)) == P2E_NONE) {
            p->culled++;
        } else if (!(meshes[m].flags & (P2E_MAT_BLEND | P2E_MAT_ADDITIVE)) || p->count >= MAX_BLENDED) {
            draw_instance(p, &meshes[m], mesh);
        } else { /* opaque now, blended later, farthest first */
            const float depth = -(v[2] * sphere[0] + v[6] * sphere[1] + v[10] * sphere[2] + v[14]);
            uint32_t at = p->count++;
            for (; at > 0 && p->far_first[at - 1u] < depth; at--) {
                p->blended[at] = p->blended[at - 1u];
                p->blended_mesh[at] = p->blended_mesh[at - 1u];
                p->far_first[at] = p->far_first[at - 1u];
            }
            p->blended[at] = m;
            p->blended_mesh[at] = mesh;
            p->far_first[at] = depth;
        }
    }
}

static uint32_t draw_view(const P2eWorld *w, const P2eRenderer *r, const P2eView *view)
{
    const P2eSceneHeader *s = w->scene;
    const P2eMeshInstance *meshes = (const P2eMeshInstance *)p2e_section(s, P2E_SEC_MESH);
    const P2eCluster *clusters = (const P2eCluster *)p2e_section(s, P2E_SEC_CLUSTER);
    MeshPass p;
    uint32_t c, m;
    p.w = w;
    p.r = r;
    p.culled = p.count = 0;
    p.frustum.v = view->view.m;
    p.frustum.tan_y = tanf(view->fov_y * 0.5f);
    p.frustum.tan_x = p.frustum.tan_y * (4.0f / 3.0f);
    p.frustum.k_x = sqrtf(1.0f + p.frustum.tan_x * p.frustum.tan_x);
    p.frustum.k_y = sqrtf(1.0f + p.frustum.tan_y * p.frustum.tan_y);
    p.frustum.near_z = view->near_z;
    p.frustum.far_z = view->far_z;
    r->set_view(r->ctx, view);
    for (c = 0; c < p2e_count(s, P2E_SEC_CLUSTER); c++) {
        const float *box = w->cluster_boxes + 6u * c;
        const uint32_t first = clusters[c].first, end = first + clusters[c].count;
        float sphere[4], half = 0.0f;
        int k, kind;
        for (k = 0; k < 3; k++) {
            sphere[k] = (box[k] + box[3 + k]) * 0.5f;
            half += (box[3 + k] - sphere[k]) * (box[3 + k] - sphere[k]);
        }
        sphere[3] = sqrtf(half);
        kind = classify(&p.frustum, sphere);
        if (kind == OUTSIDE) {
            for (m = first; m < end; m++) p.culled += w->visible[meshes[m].entity];
        } else {
            draw_range(&p, first, end, kind == INSIDE);
        }
    }
    if (!p2e_count(s, P2E_SEC_CLUSTER)) draw_range(&p, 0, p2e_count(s, P2E_SEC_MESH), 0);
    for (m = 0; m < p.count; m++) draw_instance(&p, &meshes[p.blended[m]], p.blended_mesh[m]);
    return p.culled;
}

static uint32_t draw_meshes(const P2eWorld *w, const P2eRenderer *r)
{
    const P2eSceneHeader *s = w->scene;
    const P2eCamera *cameras = (const P2eCamera *)p2e_section(s, P2E_SEC_CAMERA);
    uint32_t i;
    if (w->view_override) return draw_view(w, r, w->view_override);
    for (i = 0; i < p2e_count(s, P2E_SEC_CAMERA); i++) {
        const P2eCamera *c = &cameras[i];
        P2eView view;
        if (!w->visible[c->entity] || !p2e_mat4_inverse_affine(&view.view, &w->matrices[c->entity])) continue;
        view.fov_y = c->fov_y;
        view.near_z = c->near_z;
        view.far_z = c->far_z;
        view.environment = p2e_scene_environment(s);
        return draw_view(w, r, &view);
    }
    return 0;
}

uint32_t p2e_world_draw(const P2eWorld *w, const P2eRenderer *r)
{
    const P2eSceneHeader *s = w->scene;
    const P2eSprite *sprites = (const P2eSprite *)p2e_section(s, P2E_SEC_SPRITE);
    const P2eTilemap *maps = (const P2eTilemap *)p2e_section(s, P2E_SEC_TILEMAP);
    const P2eText *texts = (const P2eText *)p2e_section(s, P2E_SEC_TEXT);
    const uint32_t *items = (const uint32_t *)p2e_section(s, P2E_SEC_DRAW);
    const uint32_t culled = draw_meshes(w, r);
    Batch batch;
    uint32_t i;
    batch.renderer = r;
    batch.count = 0;
    batch.texture = P2E_NONE;
    batch.color = NULL;
    batch.width = w->view_size[0];
    batch.height = w->view_size[1];
    for (i = 0; i < p2e_count(s, P2E_SEC_DRAW); i++) {
        const uint32_t index = P2E_DRAW_INDEX(items[i]);
        if (P2E_DRAW_KIND(items[i]) == P2E_DRAW_SPRITE) draw_sprite_item(w, &batch, &sprites[index]);
        else if (P2E_DRAW_KIND(items[i]) == P2E_DRAW_TILEMAP) draw_tilemap_item(w, &batch, &maps[index]);
        else draw_text_item(w, &batch, &texts[index]);
    }
    if (w->fade > 0.0f) {
        const uint8_t black[4] = {0, 0, 0, (uint8_t)(w->fade * 255.0f + 0.5f)};
        flush(&batch);
        begin(&batch, P2E_NONE, black);
        quad(&batch, 0.0f, 0.0f, batch.width, batch.height, 0.0f, 0.0f, 0.0f, 0.0f);
        flush(&batch); /* before `black` goes out of scope */
    }
    flush(&batch);
    return culled;
}
