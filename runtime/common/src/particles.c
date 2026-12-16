/* Particle emitters (C21): the simulation, and the streams a renderer draws.
 * Births, deaths, lifetimes and colours are counted in integers, so they are
 * the same on every machine; positions are floats and may differ by rounding. */
#include "internal.h"

#if P2E_FEATURE_PARTICLES

#include <math.h>
#include <string.h>

#define STEP (1.0f / 60.0f)
#define TWO_PI 6.28318531f

static const P2eEmitter *record_of(const P2eWorld *w, uint32_t index)
{
    return (const P2eEmitter *)p2e_section(w->scene, P2E_SEC_EMITTER) + index;
}

static size_t vertices_of(const P2eEmitter *e) { return (size_t)e->max * ((e->flags & P2E_EMITTER_CANVAS) ? 2u : 6u); }

/* Position and colour streams, each aligned. */
static size_t stream_bytes(const P2eEmitter *e)
{
    const size_t n = vertices_of(e);
    return P2E_ROUND_UP(n * 4u * sizeof(float)) + P2E_ROUND_UP(n * 4u);
}

size_t p2e_particles_memory(const P2eSceneHeader *s)
{
    const P2eEmitter *e = (const P2eEmitter *)p2e_section(s, P2E_SEC_EMITTER);
    size_t i, particles = 0, streams = 0;
    if (!p2e_count(s, P2E_SEC_EMITTER)) return 0;
    for (i = 0; i < p2e_count(s, P2E_SEC_EMITTER); i++) {
        particles += e[i].max;
        streams += stream_bytes(&e[i]);
    }
    return P2E_ROUND_UP(sizeof(struct P2eParticles)) + P2E_ROUND_UP(particles * sizeof(P2eParticle)) + streams;
}

void p2e_particles_init(P2eWorld *w, uint8_t *arena)
{
    const uint32_t count = p2e_count(w->scene, P2E_SEC_EMITTER);
    struct P2eParticles *p;
    size_t particles = 0, streams = 0;
    uint32_t i;
    w->particles = NULL;
    if (!count) return;
    p = w->particles = (struct P2eParticles *)arena;
    memset(p, 0, sizeof *p);
    for (i = 0; i < count; i++) {
        const P2eEmitter *e = record_of(w, i);
        P2eEmitterState *s = &p->emitter[i];
        s->first = (uint16_t)particles;
        s->positions = (uint32_t)streams;
        s->colors = (uint32_t)(streams + P2E_ROUND_UP(vertices_of(e) * 4u * sizeof(float)));
        particles += e->max;
        streams += stream_bytes(e);
    }
    arena += P2E_ROUND_UP(sizeof *p);
    p->pool = (P2eParticle *)arena;
    p->streams = arena + P2E_ROUND_UP(particles * sizeof(P2eParticle));
}

static uint32_t next_random(uint32_t *state)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *state = x;
}

/* 0 <= n < 1, every value exact in a float. */
static float next_unit(uint32_t *state) { return (float)(next_random(state) >> 8) * (1.0f / 16777216.0f); }

static void stop(P2eEmitterState *s)
{
    s->started = 0;
    s->live = s->asked = 0;
}

/* Nonzero if the emitter runs: one that was just enabled starts over here, and
 * one that no longer is loses its particles. */
static int awake(const P2eWorld *w, uint32_t index)
{
    const P2eEmitter *e = record_of(w, index);
    P2eEmitterState *s = &w->particles->emitter[index];
    if (!p2e_enabled(w, e->entity)) {
        stop(s);
        return 0;
    }
    if (!s->started) {
        s->started = 1;
        s->random = e->seed;
        s->owed = 0;
        s->live = 0;
        s->on = (e->flags & P2E_EMITTER_EMITTING) != 0;
        s->asked = s->on ? e->burst : 0;
    }
    return 1;
}

static void unit_or(float v[3], float x, float y, float z)
{
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (length > 1e-6f) {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    } else {
        v[0] = x;
        v[1] = y;
        v[2] = z;
    }
}

static void cross(float out[3], const float a[3], const float b[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

/* One particle at the entity, along a random direction within the spread of its
 * up axis. */
static void born(const P2eWorld *w, const P2eEmitter *e, uint32_t *random, P2eParticle *p)
{
    const float *m = w->matrices[e->entity].m;
    const int canvas = (e->flags & P2E_EMITTER_CANVAS) != 0;
    const float a = next_unit(random), b = next_unit(random), c = next_unit(random);
    float direction[3], speed = e->speed + e->speed_vary * (2.0f * c - 1.0f);
    const uint32_t range = 2u * e->life_vary + 1u;
    int32_t life = (int32_t)e->life - (int32_t)e->life_vary +
                   (int32_t)(((uint64_t)(next_random(random) >> 8) * range) >> 24);
    int k;
    if (canvas) { /* up is the entity's -y */
        const float angle = (2.0f * a - 1.0f) * e->spread, cosine = cosf(angle), sine = sinf(angle);
        float up[3] = {-m[4], -m[5], 0.0f};
        unit_or(up, 0.0f, -1.0f, 0.0f);
        direction[0] = up[0] * cosine - up[1] * sine;
        direction[1] = up[0] * sine + up[1] * cosine;
        direction[2] = 0.0f;
    } else { /* evenly over the cap of the sphere around up */
        const float cosine = 1.0f - a * (1.0f - cosf(e->spread)), sine = sqrtf(fmaxf(0.0f, 1.0f - cosine * cosine));
        const float turn = b * TWO_PI, along = cosf(turn) * sine, across = sinf(turn) * sine;
        float up[3] = {m[4], m[5], m[6]}, side[3], front[3], helper[3] = {1.0f, 0.0f, 0.0f};
        unit_or(up, 0.0f, 1.0f, 0.0f);
        if (fabsf(up[0]) > 0.9f) {
            helper[0] = 0.0f;
            helper[2] = 1.0f;
        }
        cross(side, up, helper);
        unit_or(side, 0.0f, 0.0f, 1.0f);
        cross(front, up, side);
        for (k = 0; k < 3; k++) direction[k] = up[k] * cosine + side[k] * along + front[k] * across;
    }
    if (speed < 0.0f) speed = 0.0f;
    for (k = 0; k < 3; k++) {
        p->position[k] = m[12 + k];
        p->velocity[k] = direction[k] * speed;
    }
    if (canvas) p->position[2] = 0.0f;
    p->age = 0;
    p->life = (uint16_t)(life < 1 ? 1 : life);
}

void p2e_particles_update(P2eWorld *w)
{
    uint32_t i;
    if (!w->particles) return;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_EMITTER); i++) {
        const P2eEmitter *e = record_of(w, i);
        P2eEmitterState *s = &w->particles->emitter[i];
        P2eParticle *pool;
        float fall;
        uint32_t n = 0, j = 0, room;
        if (!awake(w, i)) continue;
        pool = w->particles->pool + s->first;
        fall = ((e->flags & P2E_EMITTER_CANVAS) ? e->gravity : -e->gravity) * STEP;
        while (j < s->live) {
            P2eParticle *p = &pool[j];
            if (++p->age >= p->life) {
                *p = pool[--s->live];
                continue;
            }
            p->velocity[1] += fall;
            p->position[0] += p->velocity[0] * STEP;
            p->position[1] += p->velocity[1] * STEP;
            p->position[2] += p->velocity[2] * STEP;
            j++;
        }
        if (s->on) {
            s->owed += e->rate;
            n = s->owed >> 16;
            s->owed &= 0xFFFFu;
        }
        n += s->asked;
        s->asked = 0;
        room = (uint32_t)e->max - s->live;
        if (n > room) n = room; /* a full emitter gives no birth */
        while (n--) born(w, e, &s->random, &pool[s->live++]);
    }
}

static int32_t emitter_of(const P2eWorld *w, uint32_t entity)
{
    uint32_t i;
    if (!w->particles) return -1;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_EMITTER); i++)
        if (record_of(w, i)->entity == entity) return (int32_t)i;
    return -1;
}

void p2e_particles_reset(P2eWorld *w, uint32_t entity)
{
    uint32_t i;
    if (!w->particles) return;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_EMITTER); i++) {
        int32_t at;
        for (at = (int32_t)record_of(w, i)->entity; at >= 0; at = w->entities[at].parent)
            if ((uint32_t)at == entity) {
                stop(&w->particles->emitter[i]);
                break;
            }
    }
}

uint32_t p2e_emit(P2eWorld *w, uint32_t entity, uint32_t count)
{
    const int32_t i = emitter_of(w, entity);
    P2eEmitterState *s;
    uint32_t room;
    if (i < 0 || !awake(w, (uint32_t)i)) return 0;
    s = &w->particles->emitter[i];
    room = (uint32_t)record_of(w, (uint32_t)i)->max - s->live - s->asked;
    if (count > room) count = room;
    s->asked = (uint16_t)(s->asked + count);
    return count;
}

void p2e_emission(P2eWorld *w, uint32_t entity, int on)
{
    const int32_t i = emitter_of(w, entity);
    if (i >= 0 && awake(w, (uint32_t)i)) w->particles->emitter[i].on = on != 0;
}

uint32_t p2e_particle_count(const P2eWorld *w, uint32_t entity)
{
    const int32_t i = emitter_of(w, entity);
    const P2eEmitterState *s;
    const P2eEmitter *e;
    if (i < 0 || !p2e_enabled(w, entity)) return 0;
    s = &w->particles->emitter[i];
    e = record_of(w, (uint32_t)i);
    if (s->started) return (uint32_t)s->live + s->asked;
    return (e->flags & P2E_EMITTER_EMITTING) ? e->burst : 0; /* before its first step */
}

void p2e_particles_preview(P2eWorld *w) { p2e_particles_update(w); }

/* The size and the colour a particle has now. */
static float look(const P2eEmitter *e, const P2eParticle *p, uint8_t color[4])
{
    const uint32_t age = p->age, left = (uint32_t)p->life - age;
    int k;
    for (k = 0; k < 4; k++)
        color[k] = (uint8_t)(((uint32_t)e->color[0][k] * left + (uint32_t)e->color[1][k] * age + p->life / 2u) / p->life);
    return e->size[0] + (e->size[1] - e->size[0]) * ((float)age / (float)p->life);
}

static uint32_t world_streams(const P2eParticle *pool, uint32_t live, const P2eEmitter *e, const float *v,
                              float *out, uint8_t *colors, float bounds[4])
{
    /* Corners in the order of P2E_PARTICLE_UV, in camera right and up. */
    static const signed char corner[6][2] = {{-1, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, -1}, {1, 1}};
    float right[3] = {v[0], v[4], v[8]}, up[3] = {v[1], v[5], v[9]}, low[3], high[3], most = 0.0f, half_diagonal = 0.0f;
    uint32_t i;
    int c, k;
    unit_or(right, 1.0f, 0.0f, 0.0f);
    unit_or(up, 0.0f, 1.0f, 0.0f);
    for (i = 0; i < live; i++) {
        const P2eParticle *p = &pool[i];
        uint8_t color[4];
        const float half = 0.5f * look(e, p, color);
        for (k = 0; k < 3; k++) {
            if (!i || p->position[k] < low[k]) low[k] = p->position[k];
            if (!i || p->position[k] > high[k]) high[k] = p->position[k];
        }
        if (half > most) most = half;
        for (c = 0; c < 6; c++, out += 4, colors += 4) {
            const float x = half * (float)corner[c][0], y = half * (float)corner[c][1];
            for (k = 0; k < 3; k++) out[k] = p->position[k] + right[k] * x + up[k] * y;
            out[3] = 1.0f;
            memcpy(colors, color, 4);
        }
    }
    for (k = 0; k < 3; k++) {
        bounds[k] = (low[k] + high[k]) * 0.5f;
        half_diagonal += (high[k] - bounds[k]) * (high[k] - bounds[k]);
    }
    bounds[3] = sqrtf(half_diagonal) + most * 1.41421356f;
    return live;
}

/* Canvas rectangles, clipped to the view as every quad is. */
static uint32_t canvas_streams(const P2eWorld *w, const P2eParticle *pool, uint32_t live, const P2eEmitter *e,
                               float *out, uint8_t *colors)
{
    uint32_t i, drawn = 0;
    for (i = 0; i < live; i++) {
        const P2eParticle *p = &pool[i];
        uint8_t color[4];
        const float size = look(e, p, color), half = 0.5f * size;
        float x0 = p->position[0] - w->camera[0] - half, y0 = p->position[1] - w->camera[1] - half;
        float x1 = x0 + size, y1 = y0 + size, u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
        if (!(x1 > 0.0f && y1 > 0.0f && x0 < w->view_size[0] && y0 < w->view_size[1] && x1 > x0 && y1 > y0)) continue;
        if (x0 < 0.0f) { u0 = -x0 / size; x0 = 0.0f; }
        if (y0 < 0.0f) { v0 = -y0 / size; y0 = 0.0f; }
        if (x1 > w->view_size[0]) { u1 -= (x1 - w->view_size[0]) / size; x1 = w->view_size[0]; }
        if (y1 > w->view_size[1]) { v1 -= (y1 - w->view_size[1]) / size; y1 = w->view_size[1]; }
        out[0] = x0; out[1] = y0; out[2] = u0; out[3] = v0;
        out[4] = x1; out[5] = y1; out[6] = u1; out[7] = v1;
        memcpy(colors, color, 4);
        memcpy(colors + 4, color, 4);
        out += 8;
        colors += 8;
        drawn++;
    }
    return drawn;
}

int p2e_particles_streams(const P2eWorld *w, uint32_t index, const P2eMat4 *view, P2eParticleDraw *draw)
{
    const P2eEmitter *e = record_of(w, index);
    const P2eEmitterState *s = &w->particles->emitter[index];
    const P2eParticle *pool = w->particles->pool + s->first;
    float *positions = (float *)(w->particles->streams + s->positions);
    uint8_t *colors = w->particles->streams + s->colors;
    if (!s->started || !s->live || !w->visible[e->entity]) return 0;
    draw->texture = e->texture;
    draw->flags = ((e->flags & P2E_EMITTER_ADDITIVE) ? P2E_MAT_ADDITIVE : P2E_MAT_BLEND) | P2E_MAT_DOUBLE_SIDED;
    draw->canvas = (e->flags & P2E_EMITTER_CANVAS) != 0;
    draw->positions = positions;
    draw->colors = colors;
    memset(draw->bounds, 0, sizeof draw->bounds);
    draw->count = draw->canvas ? canvas_streams(w, pool, s->live, e, positions, colors)
                               : world_streams(pool, s->live, e, view->m, positions, colors, draw->bounds);
    return draw->count != 0;
}

#else

uint32_t p2e_emit(P2eWorld *w, uint32_t entity, uint32_t count)
{
    (void)w, (void)entity, (void)count;
    return 0;
}

void p2e_emission(P2eWorld *w, uint32_t entity, int on) { (void)w, (void)entity, (void)on; }

uint32_t p2e_particle_count(const P2eWorld *w, uint32_t entity)
{
    (void)w, (void)entity;
    return 0;
}

#endif
