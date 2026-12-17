#include "p2e/interpolate.h"
#include "p2e/game.h"

#include <math.h>
#include <string.h>

#define PI 3.14159265f
#define TURN (PI / 32767.0f)

void p2e_interpolate_reset(P2eInterpolate *in)
{
    if (in) memset(in, 0, sizeof *in);
}

static const P2eNetWorldSnapshot *at(const P2eInterpolate *in, unsigned back)
{
    return &in->ring[(in->newest + P2E_INTERPOLATE_SNAPSHOTS - back) % P2E_INTERPOLATE_SNAPSHOTS];
}

void p2e_interpolate_push(P2eInterpolate *in, const P2eNetWorldSnapshot *snapshot)
{
    if (!in || !snapshot) return;
    if (!in->count) in->render = snapshot->next_tick - P2E_INTERPOLATE_DELAY, in->part = 0;
    else in->newest = (uint8_t)((in->newest + 1u) % P2E_INTERPOLATE_SNAPSHOTS);
    in->ring[in->newest] = *snapshot;
    if (in->count < P2E_INTERPOLATE_SNAPSHOTS) ++in->count;
    in->since = 0;
}

void p2e_interpolate_advance(P2eInterpolate *in)
{
    enum { PARTS = P2E_INTERPOLATE_PARTS, MOST = P2E_INTERPOLATE_PARTS / 4 };
    uint32_t newest;
    int32_t ahead, behind, step;
    if (!in || !in->count) return;
    newest = at(in, 0)->next_tick;
    if (in->since < UINT16_MAX) ++in->since;
    /* Where the clock should be, from the newest snapshot: never past it. */
    ahead = in->since < P2E_INTERPOLATE_DELAY ? (int32_t)in->since - (int32_t)P2E_INTERPOLATE_DELAY : 0;
    behind = (int32_t)(newest + (uint32_t)ahead - in->render);
    if (behind > P2E_INTERPOLATE_RESYNC || behind < -P2E_INTERPOLATE_RESYNC) {
        in->render = newest + (uint32_t)ahead;
        in->part = 0;
        ++in->resyncs;
        return;
    }
    /* A late or early snapshot is absorbed a little a tick. */
    step = (behind * PARTS - (int32_t)in->part) / 8;
    step = PARTS + (step > MOST ? MOST : step < -MOST ? -MOST : step);
    step += in->part;
    in->render += (uint32_t)(step / PARTS);
    in->part = (uint8_t)(step % PARTS);
    if ((int32_t)(in->render - newest) > 0 || (in->render == newest && in->part)) {
        in->render = newest;
        in->part = 0;
        ++in->held;
    }
}

int p2e_interpolate_around(const P2eInterpolate *in, const P2eNetWorldSnapshot **from,
                           const P2eNetWorldSnapshot **to, float *fraction)
{
    unsigned back;
    if (!in || !in->count || !from || !to || !fraction) return 0;
    *from = *to = at(in, 0);
    *fraction = 0.0f;
    for (back = 0; back < in->count; ++back) {
        const P2eNetWorldSnapshot *s = at(in, back);
        if ((int32_t)(in->render - s->next_tick) >= 0) {
            *from = s;
            if (back) {
                *fraction = ((float)(in->render - s->next_tick) + (float)in->part / (float)P2E_INTERPOLATE_PARTS) /
                            (float)((*to)->next_tick - s->next_tick);
            } else {
                *to = s;
            }
            return 1;
        }
        *to = s;
    }
    *from = *to; /* older than all that is kept: the oldest */
    return 1;
}

static float mixed(float a, float b, float f) { return a + (b - a) * f; }

static float turned(int16_t from, int16_t to, float f)
{
    const float a = (float)from * TURN;
    float d = (float)to * TURN - a;
    if (d > PI) d -= 2.0f * PI;
    if (d < -PI) d += 2.0f * PI;
    return a + d * f;
}

static void write_actors(P2eWorld *w, const P2eNetWorldSnapshot *from, const P2eNetWorldSnapshot *to,
                         float f, uint32_t skip)
{
    const uint32_t count = p2e_actor_count(w);
    uint32_t i;
    unsigned k;
    for (i = 0; i < count; ++i) {
        const P2eNetWorldActor *a = &from->actors[i], *b = a;
        const uint32_t index = p2e_actor_entity(w, i);
        P2ePlayerState *state = i ? &w->actors->others[i - 1u] : &w->player;
        P2eEntity *entity;
        float part = 0.0f;
        int present;
        if (i == skip || index >= p2e_entity_count(w)) continue;
        entity = &w->entities[index];
        present = i < from->actor_count && (a->flags & P2E_NET_ACTOR_ACTIVE);
        entity->flags = (entity->flags & ~P2E_ENTITY_ENABLED) | (present ? P2E_ENTITY_ENABLED : 0u);
        if (i >= from->actor_count) continue;
        if (i < to->actor_count && present && (to->actors[i].flags & P2E_NET_ACTOR_ACTIVE) &&
            to->actors[i].serial == a->serial) {
            b = &to->actors[i];
            part = f;
        }
        for (k = 0; k < 3; ++k) entity->position[k] = mixed(a->position[k], b->position[k], part);
        state->yaw = turned(a->yaw, b->yaw, part);
        state->pitch = turned(a->pitch, b->pitch, part);
        state->rise = a->rise;
        state->grounded = (a->flags & P2E_NET_ACTOR_GROUNDED) != 0;
        p2e_look_rotation(entity->rotation, state->yaw, state->pitch);
    }
}

/* An entity as a snapshot has it: its entry, or as authored. */
static void read_entity(const P2eNetWorldEntity *entry, const P2eEntity *authored, P2eEntity *out)
{
    unsigned k;
    *out = *authored;
    if (!entry) return;
    out->flags = (out->flags & ~P2E_ENTITY_ENABLED) | (entry->flags & P2E_ENTITY_ENABLED);
    for (k = 0; k < 3; ++k) out->position[k] = (float)entry->position[k] / 64.0f;
    for (k = 0; k < 4; ++k) out->rotation[k] = (float)entry->rotation[k] / 32767.0f;
}

static void blend(P2eEntity *out, const P2eEntity *to, float f, float reach)
{
    float away = 0.0f, dot = 0.0f, length = 0.0f, sign;
    unsigned k;
    /* Gone, or not there yet: it stays as it was until the clock reaches that. */
    if (!(out->flags & to->flags & P2E_ENTITY_ENABLED)) return;
    for (k = 0; k < 3; ++k) away += (to->position[k] - out->position[k]) * (to->position[k] - out->position[k]);
    if (away > reach * reach) return;
    for (k = 0; k < 3; ++k) out->position[k] = mixed(out->position[k], to->position[k], f);
    for (k = 0; k < 4; ++k) dot += out->rotation[k] * to->rotation[k];
    sign = dot < 0.0f ? -1.0f : 1.0f; /* the short way round */
    for (k = 0; k < 4; ++k) {
        out->rotation[k] = mixed(out->rotation[k], sign * to->rotation[k], f);
        length += out->rotation[k] * out->rotation[k];
    }
    if (length > 0.0f) {
        length = 1.0f / sqrtf(length);
        for (k = 0; k < 4; ++k) out->rotation[k] *= length;
    }
}

void p2e_interpolate_write(P2eWorld *w, const uint8_t *replicated, const P2eNetWorldSnapshot *from,
                           const P2eNetWorldSnapshot *to, float fraction, uint32_t skip)
{
    const P2eEntity *authored;
    const float reach = P2E_INTERPOLATE_JUMP * (float)(to->next_tick - from->next_tick);
    uint32_t i, a = 0, b = 0;
    if (!w || !w->scene || !replicated || !from || !to) return;
    authored = (const P2eEntity *)((const uint8_t *)w->scene + w->scene->section[P2E_SEC_ENTITY].offset);
    write_actors(w, from, to, fraction, skip);
    for (i = 0; i < p2e_entity_count(w); ++i)
        if ((replicated[i / 8u] >> (i % 8u)) & 1) w->entities[i] = authored[i];
    /* Both lists rise by index; an entity in neither is already as authored. */
    while (a < from->count || (from != to && b < to->count)) {
        const P2eNetWorldEntity *x = a < from->count ? &from->entities[a] : NULL;
        const P2eNetWorldEntity *y = from != to && b < to->count ? &to->entities[b] : NULL;
        uint32_t index;
        P2eEntity next;
        if (x && y && x->index != y->index) {
            if (x->index < y->index) y = NULL;
            else x = NULL;
        }
        index = x ? x->index : y->index;
        a += x != NULL;
        b += y != NULL;
        if (index >= p2e_entity_count(w)) continue;
        read_entity(x, &authored[index], &w->entities[index]);
        if (from == to) continue;
        read_entity(y, &authored[index], &next);
        blend(&w->entities[index], &next, fraction, reach);
    }
}
