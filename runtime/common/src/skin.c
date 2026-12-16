/* Poses, blending and CPU skinning, clip events, root motion and joint poses
 * (C15, C18), and the script calls that drive them. */
#include <math.h>
#include <string.h>
#include "internal.h"
#include "p2e/skin.h"

#if P2E_FEATURE_SKINNING

#define MAX_BLEND_SECONDS 10.0f
#define FRAME_TICKS (P2E_SKIN_TICKS / 30u) /* one sampled frame */
/* More than any step moves; keeps the tick count far inside 32 bits. */
#define MAX_STEP_SECONDS 60.0f

static const P2eSkinClip *clips_of(const P2eSkinHeader *h)
{
    return (const P2eSkinClip *)((const uint8_t *)h + h->clip_offset);
}

static float length_of(const P2eSkinClip *c) { return (float)(c->frame_count - 1u) / P2E_SKIN_RATE; }

static uint32_t ticks_of(float seconds) { return (uint32_t)(seconds * (float)P2E_SKIN_TICKS + 0.5f); }

/* The stretch of a clip that one step played, in ticks: from `from` to `to`,
 * which in a loop may be past `length` and once or more round. */
typedef struct Span {
    uint32_t from, to, length;
    int loop;
} Span;

/* `time` moved on by `dt` seconds at `speed`: a looping clip wraps, another
 * stops at its end. */
static Span advance(const P2eSkinClip *c, float *time, float speed, float dt, int loop)
{
    /* dt is a whole number of ticks for any fixed step, so the speed scales that
     * number and not the rounded seconds. */
    const float step = dt > 0.0f && speed > 0.0f
                           ? speed * (float)ticks_of(dt < MAX_STEP_SECONDS ? dt : MAX_STEP_SECONDS)
                           : 0.0f;
    Span s;
    s.length = (c->frame_count - 1u) * FRAME_TICKS;
    s.loop = loop && s.length;
    s.from = ticks_of(p2e_clamp(*time, 0.0f, length_of(c)));
    s.to = s.from + (uint32_t)(step + 0.5f);
    if (s.loop) {
        *time = (float)(s.to % s.length) / (float)P2E_SKIN_TICKS;
    } else {
        if (s.to > s.length) s.to = s.length;
        *time = (float)s.to / (float)P2E_SKIN_TICKS;
    }
    return s;
}

/* The two frames around a time of one clip, and how far between them. */
typedef struct Sample {
    uint32_t a, b, first; /* frames; `first` is the clip's */
    float k;
} Sample;

static Sample sample_at(const P2eSkinClip *c, float time)
{
    const float f = p2e_clamp(time, 0.0f, length_of(c)) * P2E_SKIN_RATE;
    uint32_t i = (uint32_t)f;
    Sample s;
    s.first = c->first_frame;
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

static const float *translations_of(const P2eSkinHeader *h)
{
    return (const float *)((const uint8_t *)h + h->translation_offset);
}

/* The root joint's model x and z at a tick of a clip. */
static void root_at(const P2eSkinHeader *h, const P2eSkinClip *c, uint32_t tick, float xz[2])
{
    const Sample s = sample_at(c, (float)tick / (float)P2E_SKIN_TICKS);
    const float *a = translations_of(h) + 3u * (size_t)s.a * h->joint_count;
    const float *b = translations_of(h) + 3u * (size_t)s.b * h->joint_count;
    xz[0] = a[0] + (b[0] - a[0]) * s.k;
    xz[1] = a[2] + (b[2] - a[2]) * s.k;
}

/* How far the root moved over a span, the rounds of a loop included. */
static void travel(const P2eSkinHeader *h, const P2eSkinClip *c, const Span *s, float out[2])
{
    float from[2], to[2], first[2], last[2], rounds = 0.0f;
    int k;
    root_at(h, c, s->from, from);
    root_at(h, c, s->loop ? s->to % s->length : s->to, to);
    out[0] = to[0] - from[0];
    out[1] = to[1] - from[1];
    if (s->loop && s->to >= s->length) rounds = (float)(s->to / s->length);
    if (rounds == 0.0f) return;
    root_at(h, c, 0, first);
    root_at(h, c, s->length, last);
    for (k = 0; k < 2; k++) out[k] += rounds * (last[k] - first[k]);
}

/* Steps the state and returns what the playing clip covered: nothing (a span of
 * no length) if it does not play. */
static Span step_state(const P2eSkinHeader *h, P2eSkinState *s, float dt)
{
    const int rooted = (s->flags & P2E_SKIN_ROOT_LOCKED) != 0;
    Span now = {0, 0, 0, 0}, before = now;
    float ahead[2] = {0.0f, 0.0f}, behind[2] = {0.0f, 0.0f}, weight = 1.0f;
    int k;
    s->motion[0] = s->motion[1] = 0.0f;
    if (!h->clip_count) return now;
    if (s->flags & P2E_SKIN_PLAYING) {
        now = advance(&clips_of(h)[s->clip], &s->time, s->speed, dt, (s->flags & P2E_SKIN_LOOPING) != 0);
        s->flags &= ~P2E_SKIN_FRESH;
        if (rooted) travel(h, &clips_of(h)[s->clip], &now, ahead);
    }
    if (s->blend_left > 0.0f) {
        if (s->flags & P2E_SKIN_FROM_PLAYING) {
            before = advance(&clips_of(h)[s->from], &s->from_time, s->speed, dt, (s->flags & P2E_SKIN_FROM_LOOPING) != 0);
            if (rooted) travel(h, &clips_of(h)[s->from], &before, behind);
        }
        s->blend_left -= dt;
        /* Sums of 1/60 need not reach the length exactly. */
        if (!(s->blend_left > 0.0001f)) s->blend_left = 0.0f;
        if (s->blend_length > 0.0f) weight = p2e_clamp(1.0f - s->blend_left / s->blend_length, 0.0f, 1.0f);
    }
    if (rooted)
        for (k = 0; k < 2; k++) s->motion[k] = behind[k] + (ahead[k] - behind[k]) * weight;
    return now;
}

void p2e_skin_start(P2eSkinState *s, const P2eSkinInstance *authored)
{
    memset(s, 0, sizeof *s);
    s->clip = authored->clip;
    s->speed = authored->speed;
    s->flags = (authored->flags & P2E_SKIN_AUTOPLAY ? P2E_SKIN_PLAYING | P2E_SKIN_FRESH : 0u) |
               (authored->flags & P2E_SKIN_LOOP ? P2E_SKIN_LOOPING : 0u) |
               (authored->flags & P2E_SKIN_ROOT_MOTION ? P2E_SKIN_ROOT_LOCKED : 0u);
}

void p2e_skin_step(const void *skin, P2eSkinState *s, float dt)
{
    (void)step_state((const P2eSkinHeader *)skin, s, dt);
}

uint32_t p2e_skin_find(const void *skin, uint32_t name)
{
    const P2eSkinHeader *h = (const P2eSkinHeader *)skin;
    uint32_t i;
    for (i = 0; i < h->clip_count; i++)
        if (clips_of(h)[i].name == name) return i;
    return P2E_NONE;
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

/* `locked` keeps the root's x and z at the clip's first frame. */
static void joint_pose(const P2eSkinHeader *h, const Sample *s, uint32_t joint, int locked, float q[4], float t[3])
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
    if (locked && !joint) {
        const float *first = translations + 3u * (size_t)s->first * h->joint_count;
        t[0] = first[0];
        t[2] = first[2];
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

/* The frames of a state: the clip's, and the one blended from. */
typedef struct Posing {
    Sample now, before;
    float weight; /* of `now`, while blending */
    int blending, locked;
} Posing;

static Posing posing_of(const P2eSkinHeader *h, const P2eSkinState *s)
{
    Posing p;
    p.now = sample_at(&clips_of(h)[s->clip], s->time);
    p.before = p.now;
    p.weight = 1.0f;
    p.locked = (s->flags & P2E_SKIN_ROOT_LOCKED) != 0;
    p.blending = s->blend_left > 0.0f && s->blend_length > 0.0f;
    if (p.blending) {
        p.before = sample_at(&clips_of(h)[s->from], s->from_time);
        p.weight = p2e_clamp(1.0f - s->blend_left / s->blend_length, 0.0f, 1.0f);
    }
    return p;
}

/* A joint's matrix relative to its parent. */
static void local_pose(const P2eSkinHeader *h, const Posing *p, uint32_t joint, float local[12])
{
    float q[4], t[3];
    joint_pose(h, &p->now, joint, p->locked, q, t);
    if (p->blending) {
        float old_q[4], old_t[3], mixed[4];
        int i;
        joint_pose(h, &p->before, joint, p->locked, old_q, old_t);
        nlerp(mixed, old_q, q, p->weight);
        memcpy(q, mixed, sizeof mixed);
        for (i = 0; i < 3; i++) t[i] = old_t[i] + (t[i] - old_t[i]) * p->weight;
    }
    from_pose(local, q, t);
}

static const float kIdentity[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};

void p2e_skin_palette(const void *skin, const P2eSkinState *s, float (*palette)[12])
{
    const P2eSkinHeader *h = (const P2eSkinHeader *)skin;
    const P2eSkinJoint *joints = (const P2eSkinJoint *)((const uint8_t *)h + h->joint_offset);
    float global[P2E_MAX_JOINTS][12];
    Posing p;
    uint32_t j;
    if (!h->clip_count) {
        for (j = 0; j < h->joint_count; j++) memcpy(palette[j], kIdentity, sizeof kIdentity);
        return;
    }
    p = posing_of(h, s);
    for (j = 0; j < h->joint_count; j++) { /* parents come first */
        float local[12];
        local_pose(h, &p, j, local);
        if (joints[j].parent >= 0) compose(global[j], global[joints[j].parent], local);
        else memcpy(global[j], local, sizeof local);
        compose(palette[j], global[j], joints[j].inverse_bind);
    }
}

/* The inverse of an affine 3x4; identity if it has none. */
static void invert(float out[12], const float m[12])
{
    P2eMat4 full, inverse;
    int column;
    p2e_mat4_identity(&full);
    for (column = 0; column < 4; column++) memcpy(&full.m[4 * column], &m[3 * column], 3 * sizeof(float));
    if (!p2e_mat4_inverse_affine(&inverse, &full)) p2e_mat4_identity(&inverse);
    for (column = 0; column < 4; column++) memcpy(&out[3 * column], &inverse.m[4 * column], 3 * sizeof(float));
}

void p2e_skin_joint(const void *skin, const P2eSkinState *s, uint32_t joint, float out[12])
{
    const P2eSkinHeader *h = (const P2eSkinHeader *)skin;
    const P2eSkinJoint *joints = (const P2eSkinJoint *)((const uint8_t *)h + h->joint_offset);
    uint32_t chain[P2E_MAX_JOINTS], n = 0;
    int32_t at;
    Posing p;
    if (joint >= h->joint_count) {
        memcpy(out, kIdentity, sizeof kIdentity);
        return;
    }
    if (!s || !h->clip_count) { /* the cooked inverse bind matrix is rigid, undone */
        invert(out, joints[joint].inverse_bind);
        return;
    }
    p = posing_of(h, s);
    for (at = (int32_t)joint; at >= 0; at = joints[at].parent) chain[n++] = (uint32_t)at;
    local_pose(h, &p, chain[--n], out); /* the root */
    while (n) {
        float local[12], global[12];
        local_pose(h, &p, chain[--n], local);
        compose(global, out, local);
        memcpy(out, global, sizeof global);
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

/* Queues the instance's events that the clip passed in `span`, in the order it
 * passed them, each at most once. `fresh`: the clip started here, so an event at
 * the very start of the span counts. */
static void fire(P2eWorld *w, const P2eSkinInstance *r, uint32_t clip, const Span *span, int fresh)
{
    const P2eSkinEvent *events = (const P2eSkinEvent *)p2e_section(w->scene, P2E_SEC_SKIN_EVENT) + r->first_event;
    const int wrapped = span->loop && span->to >= span->length && span->to > span->from;
    const uint32_t upto = wrapped ? span->length : span->to;
    uint32_t i, sent = 0; /* a bit per event: P2E_MAX_SKIN_EVENTS */
    for (i = 0; i < r->event_count; i++) {
        const uint32_t at = ticks_of(events[i].time);
        const uint32_t tick = at < span->length ? at : span->length;
        if (events[i].clip != clip || tick > upto || tick < span->from || (tick == span->from && !fresh)) continue;
        sent |= 1u << i;
        p2e_send(w, r->entity, events[i].name, 0);
    }
    if (!wrapped) return;
    for (i = 0; i < r->event_count; i++) { /* round again, from the start */
        if (events[i].clip != clip || (sent & 1u << i) || ticks_of(events[i].time) > span->to - span->length) continue;
        p2e_send(w, r->entity, events[i].name, 0);
    }
}

void p2e_skins_advance(P2eWorld *w, float dt)
{
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SKIN); i++) {
        const P2eSkinInstance *r = &records_of(w)[i];
        P2eSkinState *s = &w->skins[i];
        const uint32_t clip = s->clip, flags = s->flags;
        Span span;
        if (!p2e_enabled(w, r->entity)) {
            s->motion[0] = s->motion[1] = 0.0f;
            continue;
        }
        span = step_state((const P2eSkinHeader *)p2e_pak_blob(w->pak, r->skin), s, dt);
        /* Without scripts nothing would ever take them out of the queue. */
        if (r->event_count && (flags & P2E_SKIN_PLAYING) && p2e_count(w->scene, P2E_SEC_SCRIPT))
            fire(w, r, clip, &span, (flags & P2E_SKIN_FRESH) != 0);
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
    s->flags = (s->flags & ~P2E_SKIN_LOOPING) | P2E_SKIN_PLAYING | P2E_SKIN_FRESH | (loop ? P2E_SKIN_LOOPING : 0u);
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

int p2e_skin_root_motion(const P2eWorld *w, uint32_t entity, float out[3])
{
    const uint32_t i = skin_of_entity(w, entity);
    const float *m;
    int k;
    out[0] = out[1] = out[2] = 0.0f;
    if (i == P2E_NONE || !(w->skins[i].flags & P2E_SKIN_ROOT_LOCKED)) return 0;
    m = w->matrices[entity].m;
    for (k = 0; k < 3; k++) out[k] = m[k] * w->skins[i].motion[0] + m[8 + k] * w->skins[i].motion[1];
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

int p2e_skin_root_motion(const P2eWorld *w, uint32_t entity, float out[3])
{
    (void)w;
    (void)entity;
    out[0] = out[1] = out[2] = 0.0f;
    return 0;
}

#endif
