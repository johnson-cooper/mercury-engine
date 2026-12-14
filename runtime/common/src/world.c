#include <math.h>
#include <string.h>
#include "p2e/runtime.h"

#define ROUND_UP(n) (((n) + (size_t)(P2E_ALIGN - 1u)) & ~(size_t)(P2E_ALIGN - 1u))

#define JUMP_GRACE 0.1f /* seconds a jump stays possible after leaving a ledge, or queued before landing */
#define COLLISION_STEP 4.0f
#define EDGE 0.01f

static const void *section(const P2eSceneHeader *s, int which)
{
    return (const uint8_t *)s + s->section[which].offset;
}

static uint32_t count_of(const P2eSceneHeader *s, int which) { return s->section[which].count; }

static const P2ePlayer *player_of(const P2eWorld *w)
{
    return count_of(w->scene, P2E_SEC_PLAYER) ? (const P2ePlayer *)section(w->scene, P2E_SEC_PLAYER) : NULL;
}

size_t p2e_world_memory(const P2ePak *pak, uint32_t scene_entry)
{
    const P2eSceneHeader *s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    const size_t n = s->section[P2E_SEC_ENTITY].count;
    return ROUND_UP(n * sizeof(P2eEntity)) + ROUND_UP(n * sizeof(P2eMat4)) + ROUND_UP(n);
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

static void update_transforms(P2eWorld *w)
{
    uint32_t i;
    for (i = 0; i < count_of(w->scene, P2E_SEC_ENTITY); i++) { /* parents precede children */
        const P2eEntity *e = &w->entities[i];
        p2e_mat4_from_trs(&w->matrices[i], e->position, e->rotation, e->scale);
        w->visible[i] = (uint8_t)((e->flags & P2E_ENTITY_ENABLED) != 0);
        if (e->parent >= 0) {
            p2e_mat4_mul(&w->matrices[i], &w->matrices[e->parent], &w->matrices[i]);
            w->visible[i] &= w->visible[e->parent];
        }
    }
}

static float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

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
        if (hi > lo) at = hi - lo <= view[k] ? lo : clamp(at, lo, hi - view[k]);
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
    if (arena_size < p2e_world_memory(pak, scene_entry)) return P2E_ERR_MEMORY;
    s = (const P2eSceneHeader *)p2e_pak_blob(pak, scene_entry);
    n = s->section[P2E_SEC_ENTITY].count;
    memset(w, 0, sizeof *w);
    w->pak = pak;
    w->scene = s;
    w->scene_entry = scene_entry;
    w->next_scene = P2E_NONE;
    w->entities = (P2eEntity *)at;
    at += ROUND_UP(n * sizeof(P2eEntity));
    w->matrices = (P2eMat4 *)at;
    at += ROUND_UP(n * sizeof(P2eMat4));
    w->visible = at;
    w->view_size[0] = P2E_CANVAS_WIDTH;
    w->view_size[1] = P2E_CANVAS_HEIGHT;
    memcpy(w->entities, section(s, P2E_SEC_ENTITY), n * sizeof(P2eEntity));
    triggers = (const P2eTrigger *)section(s, P2E_SEC_TRIGGER);
    for (i = 0; i < count_of(s, P2E_SEC_TRIGGER); i++)
        if (triggers[i].kind == P2E_TRIGGER_COLLECT) w->collectibles++;
    player = player_of(w);
    if (player) {
        w->player.spawn[0] = w->entities[player->entity].position[0];
        w->player.spawn[1] = w->entities[player->entity].position[1];
    }
    update_transforms(w);
    update_camera(w);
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

static void play_sound(P2eWorld *w, uint32_t sound)
{
    if (sound != P2E_NONE && w->sound_count < P2E_MAX_SOUND_EVENTS) w->sounds[w->sound_count++] = sound;
}

/* Extent of the tiles with any of `mask` that overlap the box. A one-way tile
 * counts only if the box was entirely above it before this move. */
typedef struct Hit {
    float left, top, right, bottom;
} Hit;

static int overlap_tiles(const P2eWorld *w, const float box[4], uint32_t mask, float previous_bottom, Hit *hit)
{
    const P2eTilemap *maps = (const P2eTilemap *)section(w->scene, P2E_SEC_TILEMAP);
    uint32_t m;
    int found = 0;
    for (m = 0; m < count_of(w->scene, P2E_SEC_TILEMAP); m++) {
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
        x0 = clamp(x0, 0.0f, (float)(t->width - 1u));
        x1 = clamp(x1, 0.0f, (float)(t->width - 1u));
        y0 = clamp(y0, 0.0f, (float)(t->height - 1u));
        y1 = clamp(y1, 0.0f, (float)(t->height - 1u));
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
    play_sound(w, p->hurt_sound);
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
    ax = clamp(ax, -1.0f, 1.0f);
    ay = clamp(ay, -1.0f, 1.0f);
    s->velocity[0] = ax * p->move_speed;
    if (p->flags & P2E_PLAYER_TOPDOWN) {
        s->velocity[1] = ay * p->move_speed;
    } else {
        s->jump_buffer = (pressed & P2E_PAD_CROSS) ? JUMP_GRACE : s->jump_buffer - dt;
        s->coyote = s->grounded ? JUMP_GRACE : s->coyote - dt;
        if (s->jump_buffer > 0.0f && s->coyote > 0.0f) {
            s->velocity[1] = -p->jump_speed;
            s->jump_buffer = s->coyote = 0.0f;
            play_sound(w, p->jump_sound);
        }
        /* Releasing the button early makes a shorter jump. */
        if (!(held & P2E_PAD_CROSS) && s->velocity[1] < -0.4f * p->jump_speed) s->velocity[1] = -0.4f * p->jump_speed;
        s->velocity[1] += p->gravity * dt;
        if (s->velocity[1] > p->max_fall) s->velocity[1] = p->max_fall;
    }
    move_body(w, p, s->velocity[0] * dt, s->velocity[1] * dt);

    if (bounds[2] > bounds[0]) position[0] = clamp(position[0], bounds[0] + p->half_width, bounds[2] - p->half_width);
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

static void update_triggers(P2eWorld *w, const P2ePlayer *p)
{
    const P2eTrigger *triggers = (const P2eTrigger *)section(w->scene, P2E_SEC_TRIGGER);
    uint32_t i;
    for (i = 0; i < count_of(w->scene, P2E_SEC_TRIGGER) && w->next_scene == P2E_NONE; i++) {
        const P2eTrigger *t = &triggers[i];
        const float *position = w->entities[p->entity].position;
        if (!w->visible[t->entity]) continue;
        if (fabsf(position[0] - w->matrices[t->entity].m[12]) >= p->half_width + t->half_width ||
            fabsf(position[1] - w->matrices[t->entity].m[13]) >= p->half_height + t->half_height)
            continue;
        if (t->kind == P2E_TRIGGER_COLLECT) {
            w->entities[t->entity].flags &= ~P2E_ENTITY_ENABLED;
            w->visible[t->entity] = 0;
            w->collected++;
            play_sound(w, t->sound);
        } else if (t->kind == P2E_TRIGGER_HAZARD) {
            play_sound(w, t->sound);
            respawn(w, p);
        } else {
            play_sound(w, t->sound);
            w->next_scene = t->target_scene == P2E_NONE ? w->scene_entry : t->target_scene;
        }
    }
}

void p2e_world_update(P2eWorld *w, float dt, const P2eInput *input)
{
    const P2eSpin *spins = (const P2eSpin *)section(w->scene, P2E_SEC_SPIN);
    const P2eMover *movers = (const P2eMover *)section(w->scene, P2E_SEC_MOVER);
    const P2eEntity *authored = (const P2eEntity *)section(w->scene, P2E_SEC_ENTITY);
    const P2ePlayer *player = player_of(w);
    uint32_t i;
    int axis;
    if (w->next_scene != P2E_NONE) return; /* waiting for the platform to switch */
    w->time += dt;
    for (i = 0; i < count_of(w->scene, P2E_SEC_SPIN); i++) {
        for (axis = 0; axis < 3; axis++) {
            const float speed = spins[i].radians_per_second[axis];
            if (speed != 0.0f) rotate(w->entities[spins[i].entity].rotation, axis, speed * dt);
        }
    }
    for (i = 0; i < count_of(w->scene, P2E_SEC_MOVER); i++) {
        const uint32_t e = movers[i].entity;
        float phase = w->time / movers[i].period, k;
        phase -= floorf(phase);
        k = phase < 0.5f ? phase * 2.0f : 2.0f - phase * 2.0f;
        w->entities[e].position[0] = authored[e].position[0] + movers[i].offset[0] * k;
        w->entities[e].position[1] = authored[e].position[1] + movers[i].offset[1] * k;
    }
    update_transforms(w); /* tile and trigger tests read world positions */
    if (player && w->visible[player->entity]) {
        update_player(w, player, dt, input);
        update_transforms(w);
        update_triggers(w, player);
        update_transforms(w); /* a trigger may have moved the player */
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
        const P2eAnimator *a = (const P2eAnimator *)section(w->scene, P2E_SEC_ANIMATOR) + s->animator;
        uint32_t clip = is_player ? w->player.clip : (uint32_t)P2E_CLIP_IDLE;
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
    x0 = clamp(x0, 0.0f, (float)(t->width - 1u));
    y0 = clamp(y0, 0.0f, (float)(t->height - 1u));
    x1 = clamp(x1, 0.0f, (float)(t->width - 1u));
    y1 = clamp(y1, 0.0f, (float)(t->height - 1u));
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
    for (i = 0; t->text[i] && n + 10 < (int)sizeof line; i++) {
        if (t->text[i] == '{' && (t->text[i + 1] == 'c' || t->text[i + 1] == 't') && t->text[i + 2] == '}') {
            n += number(line + n, t->text[i + 1] == 'c' ? w->collected : w->collectibles);
            i += 2;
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

void p2e_world_draw(const P2eWorld *w, const P2eRenderer *r)
{
    const P2eSceneHeader *s = w->scene;
    const P2eCamera *cameras = (const P2eCamera *)section(s, P2E_SEC_CAMERA);
    const P2eMeshInstance *meshes = (const P2eMeshInstance *)section(s, P2E_SEC_MESH);
    const P2eSprite *sprites = (const P2eSprite *)section(s, P2E_SEC_SPRITE);
    const P2eTilemap *maps = (const P2eTilemap *)section(s, P2E_SEC_TILEMAP);
    const P2eText *texts = (const P2eText *)section(s, P2E_SEC_TEXT);
    const uint32_t *items = (const uint32_t *)section(s, P2E_SEC_DRAW);
    Batch batch;
    P2eMat4 view;
    uint32_t i, m;
    for (i = 0; i < count_of(s, P2E_SEC_CAMERA); i++) {
        const P2eCamera *c = &cameras[i];
        if (!w->visible[c->entity] || !p2e_mat4_inverse_affine(&view, &w->matrices[c->entity])) continue;
        r->set_camera(r->ctx, &view, c->fov_y, c->near_z, c->far_z);
        for (m = 0; m < count_of(s, P2E_SEC_MESH); m++) {
            if (w->visible[meshes[m].entity])
                r->draw_mesh(r->ctx, meshes[m].mesh, meshes[m].texture, &w->matrices[meshes[m].entity], meshes[m].color);
        }
        break;
    }
    batch.renderer = r;
    batch.count = 0;
    batch.texture = P2E_NONE;
    batch.color = NULL;
    batch.width = w->view_size[0];
    batch.height = w->view_size[1];
    for (i = 0; i < count_of(s, P2E_SEC_DRAW); i++) {
        const uint32_t index = P2E_DRAW_INDEX(items[i]);
        if (P2E_DRAW_KIND(items[i]) == P2E_DRAW_SPRITE) draw_sprite_item(w, &batch, &sprites[index]);
        else if (P2E_DRAW_KIND(items[i]) == P2E_DRAW_TILEMAP) draw_tilemap_item(w, &batch, &maps[index]);
        else draw_text_item(w, &batch, &texts[index]);
    }
    flush(&batch);
}
