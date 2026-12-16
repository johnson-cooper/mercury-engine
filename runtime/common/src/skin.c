/* Poses, blending and CPU skinning, and the script calls that drive them. */
#include <math.h>
#include <string.h>
#include "internal.h"
#include "p2e/skin.h"

#if P2E_FEATURE_SKINNING

#define MAX_BLEND_SECONDS 10.0f

static const P2eSkinClip *clips_of(const P2eSkinHeader *h)
{
    return (const P2eSkinClip *)((const uint8_t *)h + h->clip_offset);
}

static float length_of(const P2eSkinClip *c) { return (float)(c->frame_count - 1u) / P2E_SKIN_RATE; }

/* `time` moved on by `by` seconds: a looping clip wraps, another stops at
 * either end. */
static float advanced(float time, float by, float length, int loop)
{
    time += by;
    if (!(length > 0.0f)) return 0.0f;
    if (!loop) return p2e_clamp(time, 0.0f, length);
    if (time >= length || time < 0.0f) {
        time = fmodf(time, length);
        if (time < 0.0f) time += length;
    }
    return time;
}

void p2e_skin_start(P2eSkinState *s, const P2eSkinInstance *authored)
{
    memset(s, 0, sizeof *s);
    s->clip = authored->clip;
    s->speed = authored->speed;
    s->flags = (authored->flags & P2E_SKIN_AUTOPLAY ? P2E_SKIN_PLAYING : 0u) |
               (authored->flags & P2E_SKIN_LOOP ? P2E_SKIN_LOOPING : 0u);
}

void p2e_skin_step(const void *skin, P2eSkinState *s, float dt)
{
    const P2eSkinHeader *h = (const P2eSkinHeader *)skin;
    const float by = dt * s->speed;
    if (!h->clip_count) return;
    if (s->flags & P2E_SKIN_PLAYING)
        s->time = advanced(s->time, by, length_of(&clips_of(h)[s->clip]), (s->flags & P2E_SKIN_LOOPING) != 0);
    if (s->blend_left > 0.0f) {
        if (s->flags & P2E_SKIN_FROM_PLAYING)
            s->from_time = advanced(s->from_time, by, length_of(&clips_of(h)[s->from]), (s->flags & P2E_SKIN_FROM_LOOPING) != 0);
        s->blend_left -= dt;
        /* Sums of 1/60 need not reach the length exactly. */
        if (!(s->blend_left > 0.0001f)) s->blend_left = 0.0f;
    }
}

uint32_t p2e_skin_find(const void *skin, uint32_t name)
{
    const P2eSkinHeader *h = (const P2eSkinHeader *)skin;
    uint32_t i;
    for (i = 0; i < h->clip_count; i++)
        if (clips_of(h)[i].name == name) return i;
    return P2E_NONE;
}

/* The two frames around a time of one clip, and how far between them. */
typedef struct Sample {
    uint32_t a, b;
    float k;
} Sample;

static Sample sample_at(const P2eSkinClip *c, float time)
{
    const float f = p2e_clamp(time, 0.0f, length_of(c)) * P2E_SKIN_RATE;
    uint32_t i = (uint32_t)f;
    Sample s;
    if (i >= c->frame_count - 1u) {
        s.a = s.b = c->first_frame + c->frame_count - 1u;
        s.k = 0.0f;
    } else {
        s.a = c->first_frame + i;
        s.b = s.a + 1u;
        s.k = f - (float)i;
    }
    return s;
}

/* Normalized linear interpolation on the shorter arc. */
static void nlerp(float out[4], const float a[4], const float b[4], float k)
{
    const float sign = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0.0f ? -1.0f : 1.0f;
    float squared = 0.0f, scale;
    int i;
    for (i = 0; i < 4; i++) {
        out[i] = a[i] + (b[i] * sign - a[i]) * k;
        squared += out[i] * out[i];
    }
    scale = squared > 0.0f ? 1.0f / sqrtf(squared) : 0.0f;
    for (i = 0; i < 4; i++) out[i] *= scale;
}

static void joint_pose(const P2eSkinHeader *h, const Sample *s, uint32_t joint, float q[4], float t[3])
{
    const int16_t *rotations = (const int16_t *)((const uint8_t *)h + h->rotation_offset);
    const float *translations = (const float *)((const uint8_t *)h + h->translation_offset);
    const size_t a = (size_t)s->a * h->joint_count + joint, b = (size_t)s->b * h->joint_count + joint;
    float from[4], to[4];
    int i;
    for (i = 0; i < 4; i++) {
        from[i] = (float)rotations[4u * a + (unsigned)i] * (1.0f / 32767.0f);
        to[i] = (float)rotations[4u * b + (unsigned)i] * (1.0f / 32767.0f);
    }
    nlerp(q, from, to, s->k);
    for (i = 0; i < 3; i++) {
        const float x = translations[3u * a + (unsigned)i];
        t[i] = x + (translations[3u * b + (unsigned)i] - x) * s->k;
    }
}

static void from_pose(float m[12], const float q[4], const float t[3])
{
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    m[0] = 1.0f - 2.0f * (y * y + z * z);
    m[1] = 2.0f * (x * y + z * w);
    m[2] = 2.0f * (x * z - y * w);
    m[3] = 2.0f * (x * y - z * w);
    m[4] = 1.0f - 2.0f * (x * x + z * z);
    m[5] = 2.0f * (y * z + x * w);
    m[6] = 2.0f * (x * z + y * w);
    m[7] = 2.0f * (y * z - x * w);
    m[8] = 1.0f - 2.0f * (x * x + y * y);
    m[9] = t[0];
    m[10] = t[1];
    m[11] = t[2];
}

/* out = a * b, affine 3x4; out is neither of them. */
static void compose(float out[12], const float a[12], const float b[12])
{
    int column;
    for (column = 0; column < 4; column++) {
        const float x = b[3 * column], y = b[3 * column + 1], z = b[3 * column + 2];
        out[3 * column] = a[0] * x + a[3] * y + a[6] * z;
        out[3 * column + 1] = a[1] * x + a[4] * y + a[7] * z;
        out[3 * column + 2] = a[2] * x + a[5] * y + a[8] * z;
    }
    out[9] += a[9];
    out[10] += a[10];
    out[11] += a[11];
}

void p2e_skin_palette(const void *skin, const P2eSkinState *s, float (*palette)[12])
{
    const P2eSkinHeader *h = (const P2eSkinHeader *)skin;
    const P2eSkinJoint *joints = (const P2eSkinJoint *)((const uint8_t *)h + h->joint_offset);
    float global[P2E_MAX_JOINTS][12], weight = 0.0f;
    Sample now, before;
    int blending;
    uint32_t j;
    if (!h->clip_count) {
        static const float identity[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
        for (j = 0; j < h->joint_count; j++) memcpy(palette[j], identity, sizeof identity);
        return;
    }
    now = sample_at(&clips_of(h)[s->clip], s->time);
    before = now;
    blending = s->blend_left > 0.0f && s->blend_length > 0.0f;
    if (blending) {
        before = sample_at(&clips_of(h)[s->from], s->from_time);
        weight = p2e_clamp(1.0f - s->blend_left / s->blend_length, 0.0f, 1.0f);
    }
    for (j = 0; j < h->joint_count; j++) { /* parents come first */
        float q[4], t[3], local[12];
        joint_pose(h, &now, j, q, t);
        if (blending) {
            float old_q[4], old_t[3], mixed[4];
            int i;
            joint_pose(h, &before, j, old_q, old_t);
            nlerp(mixed, old_q, q, weight);
            memcpy(q, mixed, sizeof mixed);
            for (i = 0; i < 3; i++) t[i] = old_t[i] + (t[i] - old_t[i]) * weight;
        }
        from_pose(local, q, t);
        if (joints[j].parent >= 0) compose(global[j], global[joints[j].parent], local);
        else memcpy(global[j], local, sizeof local);
        compose(palette[j], global[j], joints[j].inverse_bind);
    }
}

void p2e_skin_vertices(const void *skin, const float (*palette)[12], const float *positions, const float *normals,
                       float *out_positions, float *out_normals)
{
    const P2eSkinHeader *h = (const P2eSkinHeader *)skin;
    const P2eSkinVertex *weights = (const P2eSkinVertex *)((const uint8_t *)h + h->vertex_offset);
    float blended[12];
    uint32_t v;
    for (v = 0; v < h->vertex_count; v++, positions += 4, normals += 4, out_positions += 4, out_normals += 4) {
        const float *m = palette[weights[v].joint[0]];
        const float px = positions[0], py = positions[1], pz = positions[2];
        const float nx = normals[0], ny = normals[1], nz = normals[2];
        float x, y, z, squared, scale;
        if (weights[v].weight[1]) {
            const float *other = palette[weights[v].joint[1]];
            const float k = (float)weights[v].weight[1] * (1.0f / 255.0f);
            int i;
            for (i = 0; i < 12; i++) blended[i] = m[i] + (other[i] - m[i]) * k;
            m = blended;
        }
        out_positions[0] = m[0] * px + m[3] * py + m[6] * pz + m[9];
        out_positions[1] = m[1] * px + m[4] * py + m[7] * pz + m[10];
        out_positions[2] = m[2] * px + m[5] * py + m[8] * pz + m[11];
        out_positions[3] = 1.0f;
        x = m[0] * nx + m[3] * ny + m[6] * nz;
        y = m[1] * nx + m[4] * ny + m[7] * nz;
        z = m[2] * nx + m[5] * ny + m[8] * nz;
        squared = x * x + y * y + z * z;
        scale = squared > 0.0f ? 1.0f / sqrtf(squared) : 0.0f;
        out_normals[0] = x * scale;
        out_normals[1] = y * scale;
        out_normals[2] = z * scale;
        out_normals[3] = 0.0f;
    }
}

/* --- In a world ------------------------------------------------------------ */

static const P2eSkinInstance *records_of(const P2eWorld *w)
{
    return (const P2eSkinInstance *)p2e_section(w->scene, P2E_SEC_SKIN);
}

void p2e_skins_advance(P2eWorld *w, float dt)
{
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SKIN); i++) {
        const P2eSkinInstance *r = &records_of(w)[i];
        if (p2e_enabled(w, r->entity)) p2e_skin_step(p2e_pak_blob(w->pak, r->skin), &w->skins[i], dt);
    }
}

void p2e_skins_reset(P2eWorld *w, uint32_t entity)
{
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SKIN); i++)
        if (records_of(w)[i].entity == entity) p2e_skin_start(&w->skins[i], &records_of(w)[i]);
}

/* The index of the entity's skin record, or P2E_NONE. */
static uint32_t skin_of_entity(const P2eWorld *w, uint32_t entity)
{
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SKIN); i++)
        if (records_of(w)[i].entity == entity) return i;
    return P2E_NONE;
}

int p2e_skin_play(P2eWorld *w, uint32_t entity, uint32_t clip, float blend_seconds, int loop)
{
    const uint32_t i = skin_of_entity(w, entity);
    const P2eSkinHeader *h;
    P2eSkinState *s;
    uint32_t to;
    if (i == P2E_NONE) return 0;
    h = (const P2eSkinHeader *)p2e_pak_blob(w->pak, records_of(w)[i].skin);
    to = p2e_skin_find(h, clip);
    if (to == P2E_NONE) return 0;
    s = &w->skins[i];
    /* Asking again for the clip that is playing does not start it over, so a
     * script may ask in every step. */
    if (s->clip == to && (s->flags & P2E_SKIN_PLAYING) && !p2e_skin_finished(w, entity)) {
        s->flags = (s->flags & ~P2E_SKIN_LOOPING) | (loop ? P2E_SKIN_LOOPING : 0u);
        return 1;
    }
    if (blend_seconds > 0.0f) {
        s->from = s->clip;
        s->from_time = s->time;
        s->flags = (s->flags & ~(P2E_SKIN_FROM_PLAYING | P2E_SKIN_FROM_LOOPING)) |
                   (s->flags & P2E_SKIN_PLAYING ? P2E_SKIN_FROM_PLAYING : 0u) |
                   (s->flags & P2E_SKIN_LOOPING ? P2E_SKIN_FROM_LOOPING : 0u);
        s->blend_length = s->blend_left = blend_seconds < MAX_BLEND_SECONDS ? blend_seconds : MAX_BLEND_SECONDS;
    } else {
        s->blend_length = s->blend_left = 0.0f;
    }
    s->clip = to;
    s->time = 0.0f;
    s->flags = (s->flags & ~P2E_SKIN_LOOPING) | P2E_SKIN_PLAYING | (loop ? P2E_SKIN_LOOPING : 0u);
    return 1;
}

uint32_t p2e_skin_clip(const P2eWorld *w, uint32_t entity)
{
    const uint32_t i = skin_of_entity(w, entity);
    const P2eSkinHeader *h;
    if (i == P2E_NONE) return 0;
    h = (const P2eSkinHeader *)p2e_pak_blob(w->pak, records_of(w)[i].skin);
    return h->clip_count ? clips_of(h)[w->skins[i].clip].name : 0;
}

int p2e_skin_finished(const P2eWorld *w, uint32_t entity)
{
    const uint32_t i = skin_of_entity(w, entity);
    const P2eSkinHeader *h;
    const P2eSkinState *s;
    if (i == P2E_NONE) return 0;
    h = (const P2eSkinHeader *)p2e_pak_blob(w->pak, records_of(w)[i].skin);
    s = &w->skins[i];
    return h->clip_count && (s->flags & (P2E_SKIN_PLAYING | P2E_SKIN_LOOPING)) == P2E_SKIN_PLAYING &&
           s->time >= length_of(&clips_of(h)[s->clip]) - 0.0001f;
}

int p2e_skin_set_speed(P2eWorld *w, uint32_t entity, float speed)
{
    const uint32_t i = skin_of_entity(w, entity);
    if (i == P2E_NONE || !(speed >= 0.0f && speed <= P2E_MAX_SKIN_SPEED)) return 0;
    w->skins[i].speed = speed;
    return 1;
}

#else

/* Scripts still link; no scene of this build has a skin. */
int p2e_skin_play(P2eWorld *w, uint32_t entity, uint32_t clip, float blend_seconds, int loop)
{
    (void)w;
    (void)entity;
    (void)clip;
    (void)blend_seconds;
    (void)loop;
    return 0;
}

uint32_t p2e_skin_clip(const P2eWorld *w, uint32_t entity)
{
    (void)w;
    (void)entity;
    return 0;
}

int p2e_skin_finished(const P2eWorld *w, uint32_t entity)
{
    (void)w;
    (void)entity;
    return 0;
}

int p2e_skin_set_speed(P2eWorld *w, uint32_t entity, float speed)
{
    (void)w;
    (void)entity;
    (void)speed;
    return 0;
}

#endif
