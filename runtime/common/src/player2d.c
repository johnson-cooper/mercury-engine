#include <math.h>
#include "internal.h"

#define JUMP_GRACE 0.1f /* seconds a jump stays possible after leaving a ledge, or queued before landing */
#define COLLISION_STEP 4.0f
#define EDGE 0.01f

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

void p2e_player2d_respawn(P2eWorld *w, const P2ePlayer *p)
{
    float *position = w->entities[p->entity].position;
    position[0] = w->player.spawn[0];
    position[1] = w->player.spawn[1];
    w->player.velocity[0] = w->player.velocity[1] = 0.0f;
    w->player.coyote = w->player.jump_buffer = 0.0f;
    p2e_play_sound(w, p->hurt_sound);
}

void p2e_player2d_update(P2eWorld *w, const P2ePlayer *p, float dt, const P2eInput *input)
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
        p2e_player2d_respawn(w, p);

    if (s->velocity[0] < 0.0f) s->facing_left = 1;
    if (s->velocity[0] > 0.0f) s->facing_left = 0;
    if (!(p->flags & P2E_PLAYER_TOPDOWN) && !s->grounded) clip = s->velocity[1] < 0.0f ? P2E_CLIP_JUMP : P2E_CLIP_FALL;
    else clip = s->velocity[0] != 0.0f || ((p->flags & P2E_PLAYER_TOPDOWN) && s->velocity[1] != 0.0f) ? P2E_CLIP_RUN : P2E_CLIP_IDLE;
    s->animation_time = clip == s->clip ? s->animation_time + dt : 0.0f;
    s->clip = clip;
}
