#include <math.h>
#include <string.h>
#include "internal.h"
#include "p2e/utf8.h"
#include "p2e/text_token.h"

#define MAX_BLENDED 64 /* blended meshes sorted per frame; later ones are not sorted */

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
    if (width <= 0.0f || height <= 0.0f) return;
    rotation = atan2f(ay, ax);
    {
        const uint8_t *color = (s->entity == w->menu_focus && w->menu_highlight[3]) ? w->menu_highlight : s->color;
        if (fabsf(rotation) < 0.001f) {
            begin(b, s->texture, color);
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
            memcpy(d.color, color, 4);
            b->renderer->draw_sprite(b->renderer->ctx, &d);
        }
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

/* At most 31 four-byte tokens, each expanding to 127 bytes, a space and three digits. */
#define EXPANDED_TEXT_BYTES ((P2E_TEXT_CAPACITY / 4) * (P2E_DATA_STRING + 4))

static int expand_text(const P2eWorld *w, const P2eText *t, char *line)
{
    int n = 0;
    const char *p = t->text;
    const char *end = p + strlen(p);
    /* Preserve the original single-line bitmap field's visible byte limit. */
    if (!(t->flags & (P2E_TEXT_FONT | P2E_TEXT_MULTILINE)) && (size_t)(end - p) >= P2E_BITMAP_TEXT_CAPACITY)
        end = p + P2E_BITMAP_TEXT_CAPACITY - 1;
    while (p != end && n < (int)(EXPANDED_TEXT_BYTES - 16u)) {
        unsigned var;
        uint32_t ui_key = 0;
        unsigned length = p2e_data_token(p);
        if (length && length <= (unsigned)(end - p)) {
            unsigned count;
            const char *value = p2e_data_token_string(w, p[1], p[2], &count);
            size_t bytes = strlen(value);
            if ((size_t)(EXPANDED_TEXT_BYTES - 16 - n) < bytes) bytes = (size_t)(EXPANDED_TEXT_BYTES - 16 - n);
            memcpy(line + n, value, bytes);
            n += (int)bytes;
            if (count) {
                if (bytes) line[n++] = ' ';
                n += number(line + n, count);
            }
            p += length;
            continue;
        }
        length = p2e_ui_token(p, &ui_key);
        if (length && length <= (unsigned)(end - p)) {
            const char *value = p2e_ui_lookup_text(w, ui_key);
            size_t bytes = strlen(value);
            if ((size_t)(EXPANDED_TEXT_BYTES - 16 - n) < bytes) bytes = (size_t)(EXPANDED_TEXT_BYTES - 16 - n);
            memcpy(line + n, value, bytes);
            n += (int)bytes;
            p += length;
            continue;
        }
        length = p2e_text_token(p, &var);
        if (length > (unsigned)(end - p)) length = 0;
        if (length == 3) {
            n += number(line + n, p[1] == 'c' ? w->collected : w->collectibles);
        } else if (length) {
            const int32_t value = p2e_var(w, var);
            if (value < 0) line[n++] = '-';
            n += number(line + n, value < 0 ? 0u - (uint32_t)value : (uint32_t)value);
        } else {
            line[n++] = *p++;
            continue;
        }
        p += length;
    }
    return n;
}

static const P2eGlyph *find_glyph(const P2eFontHeader *font, uint32_t code)
{
    const P2eGlyph *glyphs = (const P2eGlyph *)(font + 1);
    uint32_t lo = 0, hi = font->glyph_count;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        if (glyphs[mid].codepoint == code) return &glyphs[mid];
        if (glyphs[mid].codepoint < code) lo = mid + 1u;
        else hi = mid;
    }
    return NULL;
}

static const P2eGlyph *glyph_for(const P2eFontHeader *font, const P2eGlyph *replacement, uint32_t code)
{
    const P2eGlyph *glyph = find_glyph(font, code);
    return glyph ? glyph : replacement;
}

/* Break at the last space before overflow, or split an overlong word. */
static const char *measure_line(const P2eText *t, const P2eFontHeader *font, const P2eGlyph *replacement,
                                const char **cursor, const char *end, float *width)
{
    const char *start = *cursor, *p = start, *space = NULL;
    float space_width = 0;
    const float scale = t->glyph_size / (float)font->line_height;
    *width = 0;
    while (p != end) {
        const char *before = p;
        const uint32_t code = p2e_utf8_next(&p, end);
        float advance;
        if (code == '\n') {
            *cursor = p;
            return before;
        }
        if (code == ' ' && before != start && before[-1] != ' ') {
            space = before;
            space_width = *width;
        }
        advance = glyph_for(font, replacement, code)->advance * scale;
        if (t->wrap_width > 0 && *width + advance > t->wrap_width && before != start) {
            if (space) {
                *width = space_width;
                p = space;
                while (p != end && *p == ' ') ++p;
                if (p != end && *p == '\n') ++p;
                *cursor = p;
                return space;
            }
            *cursor = before;
            return before;
        }
        *width += advance;
    }
    *cursor = end;
    return end;
}

static void layout_cooked_text(const P2eWorld *w, Batch *b, const P2eText *t, float x, float y,
                               const char *line, const char *end, const uint8_t color[4], float bounds[4])
{
    const P2eFontHeader *font = (const P2eFontHeader *)p2e_pak_blob(w->pak, t->texture);
    const P2eTextureHeader *atlas = (const P2eTextureHeader *)p2e_pak_blob(w->pak, font->atlas);
    const P2eGlyph *replacement = find_glyph(font, '?');
    const float scale = t->glyph_size / (float)font->line_height;
    const float du = 1.0f / (float)atlas->width, dv = 1.0f / (float)atlas->height;
    if (b) begin(b, font->atlas, color);
    while (line != end) {
        const char *p = line;
        float width, pen;
        const char *last = measure_line(t, font, replacement, &line, end, &width);
        pen = x + (t->wrap_width - width) * ((float)t->alignment * 0.5f);
        while (p != last) {
            const P2eGlyph *g = glyph_for(font, replacement, p2e_utf8_next(&p, last));
            if (g->width && g->height) {
                const float left = pen + g->offset_x * scale, top = y + g->offset_y * scale;
                const float right = left + g->width * scale, bottom = top + g->height * scale;
                if (b) {
                    quad(b, left, top, right, bottom, (g->x + 0.5f) * du, (g->y + 0.5f) * dv,
                         (g->x + g->width - 0.5f) * du, (g->y + g->height - 0.5f) * dv);
                } else if (bounds[0] > bounds[2]) {
                    bounds[0] = left; bounds[1] = top;
                    bounds[2] = right; bounds[3] = bottom;
                } else {
                    bounds[0] = fminf(bounds[0], left); bounds[1] = fminf(bounds[1], top);
                    bounds[2] = fmaxf(bounds[2], right); bounds[3] = fmaxf(bounds[3], bottom);
                }
            }
            pen += g->advance * scale;
        }
        y += t->glyph_size;
    }
}

static const char *measure_bitmap_line(const P2eText *t, const char **cursor, const char *end, float *width)
{
    const char *start = *cursor, *p = start, *space = NULL;
    float space_width = 0.0f;
    *width = 0.0f;
    while (p != end) {
        const char *before = p;
        const unsigned char ch = (unsigned char)*p++;
        if (ch == '\r') {
            if (p != end && *p == '\n') ++p;
            *cursor = p;
            return before;
        }
        if (ch == '\n') {
            *cursor = p;
            return before;
        }
        if (ch == ' ' && before != start && before[-1] != ' ') {
            space = before;
            space_width = *width;
        }
        if (t->wrap_width > 0.0f && *width + t->glyph_size > t->wrap_width && before != start) {
            if (space) {
                *width = space_width;
                p = space;
                while (p != end && *p == ' ') ++p;
                if (p != end && *p == '\r') ++p;
                if (p != end && *p == '\n') ++p;
                *cursor = p;
                return space;
            }
            *cursor = before;
            return before;
        }
        *width += t->glyph_size;
    }
    *cursor = end;
    return end;
}

static void layout_bitmap_text(const P2eWorld *w, Batch *b, const P2eText *t, float x, float y,
                               const char *line, const char *end, const uint8_t color[4], float bounds[4])
{
    const P2eTextureHeader *font = b ? (const P2eTextureHeader *)p2e_pak_blob(w->pak, t->texture) : NULL;
    const float inset_u = font ? 0.5f / (float)font->width : 0.0f;
    const float inset_v = font ? 0.5f / (float)font->height : 0.0f;
    if (b) begin(b, t->texture, color);
    while (line != end) {
        const char *p = line;
        float width, pen;
        const char *last = measure_bitmap_line(t, &line, end, &width);
        pen = x + (t->wrap_width - width) * ((float)t->alignment * 0.5f);
        while (p != last) {
            int c = (unsigned char)*p++;
            if (c >= 'a' && c <= 'z') c -= 32;
            if (c != ' ') {
                if (c < 32 || c > 95) c = '?';
                if (b) {
                    const float u = (float)((c - 32) % 16) / 16.0f;
                    const float v = (float)((c - 32) / 16) / 4.0f;
                    quad(b, pen, y, pen + t->glyph_size, y + t->glyph_size, u + inset_u, v + inset_v,
                         u + 1.0f / 16.0f - inset_u, v + 0.25f - inset_v);
                } else if (bounds[0] > bounds[2]) {
                    bounds[0] = pen; bounds[1] = y;
                    bounds[2] = pen + t->glyph_size; bounds[3] = y + t->glyph_size;
                } else {
                    bounds[0] = fminf(bounds[0], pen); bounds[1] = fminf(bounds[1], y);
                    bounds[2] = fmaxf(bounds[2], pen + t->glyph_size); bounds[3] = fmaxf(bounds[3], y + t->glyph_size);
                }
            }
            pen += t->glyph_size;
        }
        y += floorf(t->glyph_size * 1.25f + 0.5f);
    }
}

int p2e_text_ink_bounds(const P2eWorld *w, const P2eText *t, float bounds[4])
{
    char line[EXPANDED_TEXT_BYTES];
    int n;
    if (!(t->flags & (P2E_TEXT_FONT | P2E_TEXT_MULTILINE))) return 0;
    n = expand_text(w, t, line);
    bounds[0] = 1.0f;
    bounds[2] = 0.0f;
    if (t->flags & P2E_TEXT_FONT) layout_cooked_text(w, NULL, t, 0.0f, 0.0f, line, line + n, NULL, bounds);
    else layout_bitmap_text(w, NULL, t, 0.0f, 0.0f, line, line + n, NULL, bounds);
    return bounds[0] <= bounds[2];
}

static void draw_text_item(const P2eWorld *w, Batch *b, const P2eText *t)
{
    const P2eTextureHeader *font;
    const uint8_t *color = t->entity == w->menu_focus ? w->menu_highlight : t->color;
    float x = w->matrices[t->entity].m[12], y = w->matrices[t->entity].m[13], inset_u, inset_v;
    char line[EXPANDED_TEXT_BYTES];
    int n, i;
    if (!w->visible[t->entity]) return;
    n = expand_text(w, t, line);
    if (!(t->flags & P2E_SCREEN_SPACE)) {
        x -= w->camera[0];
        y -= w->camera[1];
    } else {
        x += w->screen_origin[0];
        y += w->screen_origin[1];
    }
    x = floorf(x + 0.5f);
    y = floorf(y + 0.5f);
    if (t->flags & P2E_TEXT_FONT) {
        layout_cooked_text(w, b, t, x, y, line, line + n, color, NULL);
        return;
    }
    if (t->flags & P2E_TEXT_MULTILINE) {
        layout_bitmap_text(w, b, t, x, y, line, line + n, color, NULL);
        return;
    }
    font = (const P2eTextureHeader *)p2e_pak_blob(w->pak, t->texture);
    inset_u = 0.5f / (float)font->width;
    inset_v = 0.5f / (float)font->height;
    begin(b, t->texture, color);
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

/* An entry of the blended list that is an emitter, not a mesh instance. */
#define EMITTER_ENTRY 0x80000000u
#if P2E_FEATURE_PARTICLES
#define MAX_ENTRIES (MAX_BLENDED + P2E_MAX_EMITTERS)
#else
#define MAX_ENTRIES MAX_BLENDED
#endif

typedef struct MeshPass {
    const P2eWorld *w;
    const P2eRenderer *r;
    Frustum frustum;
    uint32_t culled, count;
    uint32_t blended[MAX_ENTRIES], blended_mesh[MAX_ENTRIES];
    float far_first[MAX_ENTRIES];
} MeshPass;

/* Keeps the blended list farthest first. */
static void blend_later(MeshPass *p, uint32_t what, uint32_t mesh, const float *sphere)
{
    const float *v = p->frustum.v;
    const float depth = -(v[2] * sphere[0] + v[6] * sphere[1] + v[10] * sphere[2] + v[14]);
    uint32_t at = p->count++;
    for (; at > 0 && p->far_first[at - 1u] < depth; at--) {
        p->blended[at] = p->blended[at - 1u];
        p->blended_mesh[at] = p->blended_mesh[at - 1u];
        p->far_first[at] = p->far_first[at - 1u];
    }
    p->blended[at] = what;
    p->blended_mesh[at] = mesh;
    p->far_first[at] = depth;
}

#if P2E_FEATURE_SKINNING
/* Poses and skins an instance that is about to be drawn. */
static void skin_instance(const MeshPass *p, const P2eMeshInstance *m, P2eMeshDraw *draw)
{
    const P2eWorld *w = p->w;
    const uint32_t at = w->skin_of[m - (const P2eMeshInstance *)p2e_section(w->scene, P2E_SEC_MESH)];
    const P2eSkinInstance *record;
    const P2eSkinHeader *skin;
    const P2eMeshHeader *mesh;
    float palette[P2E_MAX_JOINTS][12], *out;
    if (!at) return;
    record = (const P2eSkinInstance *)p2e_section(w->scene, P2E_SEC_SKIN) + at - 1u;
    skin = (const P2eSkinHeader *)p2e_pak_blob(w->pak, record->skin);
    if (!skin->clip_count) return; /* the bind pose is the mesh itself */
    out = p->r->skin_streams(p->r->ctx, skin->vertex_count);
    if (!out) return;
    mesh = (const P2eMeshHeader *)p2e_pak_blob(w->pak, draw->mesh);
    p2e_skin_palette(skin, &w->skins[at - 1u], palette);
    p2e_skin_vertices(skin, (const float(*)[12])palette, (const float *)((const uint8_t *)mesh + mesh->position_offset),
                      (const float *)((const uint8_t *)mesh + mesh->normal_offset), out, out + 4u * skin->vertex_count);
    draw->positions = out;
    draw->normals = out + 4u * skin->vertex_count;
    draw->bounds = skin->center; /* the radius follows */
}
#endif

static void draw_instance(const MeshPass *p, const P2eMeshInstance *m, uint32_t mesh)
{
    P2eMeshDraw draw;
    draw.mesh = mesh;
    draw.texture = m->texture;
    draw.flags = m->flags;
    draw.world = &p->w->matrices[m->entity];
    draw.color = m->color;
    draw.positions = draw.normals = draw.bounds = NULL;
#if P2E_FEATURE_SKINNING
    if (p->w->skin_of && p->r->skin_streams) skin_instance(p, m, &draw);
#endif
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
            blend_later(p, m, mesh, sphere);
        }
    }
}

/* The sphere around the camera, before everything else: it turns with the view
 * and never moves with it, and as it writes no depth its radius hides nothing.
 * The radius only keeps it between the near and far planes. */
static void draw_sky(const P2eWorld *w, const P2eRenderer *r, const P2eView *view)
{
    const P2eSky *sky = (const P2eSky *)p2e_section(w->scene, P2E_SEC_SKY);
    P2eMat4 camera, around;
    P2eMeshDraw draw;
    uint8_t color[4];
    float radius = view->near_z * 4.0f;
    if (!p2e_count(w->scene, P2E_SEC_SKY) || !p2e_mat4_inverse_affine(&camera, &view->view)) return;
    if (radius > view->far_z * 0.95f) radius = view->far_z * 0.95f;
    if (radius < view->far_z * 0.5f) radius = view->far_z * 0.5f;
    p2e_mat4_identity(&around);
    around.m[0] = around.m[5] = around.m[10] = radius;
    around.m[12] = camera.m[12];
    around.m[13] = camera.m[13];
    around.m[14] = camera.m[14];
    memcpy(color, sky->color, 3);
    color[3] = 255;
    draw.mesh = sky->mesh;
    draw.texture = sky->texture;
    draw.flags = P2E_MAT_SKY | P2E_MAT_NO_FOG;
    draw.world = &around;
    draw.color = color;
    draw.positions = draw.normals = draw.bounds = NULL;
    r->draw_mesh(r->ctx, &draw);
}

static uint32_t draw_view(const P2eWorld *w, const P2eRenderer *r, const P2eView *view)
{
    const P2eSceneHeader *s = w->scene;
    const P2eMeshInstance *meshes = (const P2eMeshInstance *)p2e_section(s, P2E_SEC_MESH);
    const P2eCluster *clusters = (const P2eCluster *)p2e_section(s, P2E_SEC_CLUSTER);
    MeshPass p;
    uint32_t c, m;
#if P2E_FEATURE_PARTICLES
    P2eParticleDraw particles[P2E_MAX_EMITTERS];
#endif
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
    draw_sky(w, r, view);
    for (c = 0; c < p2e_count(s, P2E_SEC_CLUSTER); c++) {
        const float *box = w->cluster_boxes + 6u * c;
        const uint32_t first = clusters[c].first, end = first + clusters[c].count;
        float sphere[4], half = 0.0f;
        int k, kind;
        if (box[0] > box[3]) continue; /* nothing placed: all of it is unloaded */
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
#if P2E_FEATURE_PARTICLES
    /* Each emitter takes its place among the blended meshes, as one. */
    if (w->particles && r->draw_particles) {
        const P2eEmitter *emitters = (const P2eEmitter *)p2e_section(s, P2E_SEC_EMITTER);
        for (m = 0; m < p2e_count(s, P2E_SEC_EMITTER); m++) {
            if (emitters[m].flags & P2E_EMITTER_CANVAS) continue;
            if (p2e_particles_streams(w, m, &view->view, &particles[m]) &&
                classify(&p.frustum, particles[m].bounds) != OUTSIDE)
                blend_later(&p, EMITTER_ENTRY | m, 0, particles[m].bounds);
        }
    }
#endif
    for (m = 0; m < p.count; m++) {
#if P2E_FEATURE_PARTICLES
        if (p.blended[m] & EMITTER_ENTRY) {
            r->draw_particles(r->ctx, &particles[p.blended[m] & ~EMITTER_ENTRY]);
            continue;
        }
#endif
        draw_instance(&p, &meshes[p.blended[m]], p.blended_mesh[m]);
    }
    return p.culled;
}

/* The camera's view, or 0 if it cannot be looked through now. */
static int camera_view(const P2eWorld *w, const P2eCamera *c, P2eView *view)
{
    if (!w->visible[c->entity] || !p2e_mat4_inverse_affine(&view->view, &w->matrices[c->entity])) return 0;
    view->fov_y = c->fov_y;
    view->near_z = c->near_z;
    view->far_z = c->far_z;
    view->environment = p2e_scene_environment(w->scene);
    return 1;
}

/* The camera a script chose if it can be looked through, else the first that
 * can; `view` is filled for it. */
static const P2eCamera *active_camera(const P2eWorld *w, P2eView *view)
{
    const P2eSceneHeader *s = w->scene;
    const P2eCamera *cameras = (const P2eCamera *)p2e_section(s, P2E_SEC_CAMERA);
    uint32_t i;
    for (i = 0; i < p2e_count(s, P2E_SEC_CAMERA); i++)
        if (cameras[i].entity == w->view_camera && camera_view(w, &cameras[i], view)) return &cameras[i];
    for (i = 0; i < p2e_count(s, P2E_SEC_CAMERA); i++)
        if (camera_view(w, &cameras[i], view)) return &cameras[i];
    return NULL;
}

const P2eCamera *p2e_active_camera(const P2eWorld *w)
{
    P2eView view;
    return active_camera(w, &view);
}

static uint32_t draw_meshes(const P2eWorld *w, const P2eRenderer *r)
{
    P2eView view;
    if (w->view_override) return draw_view(w, r, w->view_override);
    return active_camera(w, &view) ? draw_view(w, r, &view) : 0;
}

#if P2E_FEATURE_PARTICLES
/* Canvas particles lie over every item of the world and under whatever of the
 * HUD follows: after the last item that is not in screen space, or at the end
 * of a list without one. */
static uint32_t particle_place(const P2eSceneHeader *s)
{
    const P2eSprite *sprites = (const P2eSprite *)p2e_section(s, P2E_SEC_SPRITE);
    const P2eText *texts = (const P2eText *)p2e_section(s, P2E_SEC_TEXT);
    const uint32_t *items = (const uint32_t *)p2e_section(s, P2E_SEC_DRAW);
    uint32_t i;
    for (i = p2e_count(s, P2E_SEC_DRAW); i > 0; i--) {
        const uint32_t index = P2E_DRAW_INDEX(items[i - 1u]), kind = P2E_DRAW_KIND(items[i - 1u]);
        if (kind == P2E_DRAW_TILEMAP) return i;
        if (!((kind == P2E_DRAW_SPRITE ? sprites[index].flags : texts[index].flags) & P2E_SCREEN_SPACE)) return i;
    }
    return p2e_count(s, P2E_SEC_DRAW);
}

static void draw_canvas_particles(const P2eWorld *w, const P2eRenderer *r, Batch *b)
{
    const P2eEmitter *emitters = (const P2eEmitter *)p2e_section(w->scene, P2E_SEC_EMITTER);
    P2eParticleDraw draw;
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_EMITTER); i++) {
        if (!(emitters[i].flags & P2E_EMITTER_CANVAS) || !p2e_particles_streams(w, i, NULL, &draw)) continue;
        flush(b);
        r->draw_particles(r->ctx, &draw);
    }
}
#endif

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
#if P2E_FEATURE_PARTICLES
    const uint32_t particles = w->particles && r->draw_particles ? particle_place(s) : P2E_NONE;
    if (particles == 0) draw_canvas_particles(w, r, &batch);
#endif
    for (i = 0; i < p2e_count(s, P2E_SEC_DRAW); i++) {
        const uint32_t index = P2E_DRAW_INDEX(items[i]);
        if (P2E_DRAW_KIND(items[i]) == P2E_DRAW_SPRITE) draw_sprite_item(w, &batch, &sprites[index]);
        else if (P2E_DRAW_KIND(items[i]) == P2E_DRAW_TILEMAP) draw_tilemap_item(w, &batch, &maps[index]);
        else draw_text_item(w, &batch, &texts[index]);
#if P2E_FEATURE_PARTICLES
        if (i + 1u == particles) draw_canvas_particles(w, r, &batch);
#endif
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
