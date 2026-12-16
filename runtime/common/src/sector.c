/* World sectors (C20): which parts of a scene are wanted, and what their being
 * unloaded does to their entities. The platform brings the data; see
 * p2e/runtime.h. A build without the `sectors` feature compiles none of this. */
#include <math.h>
#include <string.h>
#include "internal.h"

#if P2E_FEATURE_SECTORS

static const P2eSector *records(const P2eWorld *w) { return (const P2eSector *)p2e_section(w->scene, P2E_SEC_SECTOR); }

size_t p2e_sectors_memory(const P2eSceneHeader *s)
{
    return p2e_count(s, P2E_SEC_SECTOR)
               ? P2E_ROUND_UP(sizeof(struct P2eSectors)) + P2E_ROUND_UP(p2e_count(s, P2E_SEC_ENTITY))
               : 0;
}

void p2e_sectors_init(P2eWorld *w, uint8_t *at)
{
    const P2eSceneHeader *s = w->scene;
    const uint32_t n = p2e_count(s, P2E_SEC_SECTOR), entities = p2e_count(s, P2E_SEC_ENTITY);
    struct P2eSectors *q;
    uint32_t i;
    if (!n) return;
    q = w->sectors = (struct P2eSectors *)at;
    memset(q, 0, sizeof *q);
    q->count = n;
    q->slots = s->sector_slots;
    q->of = at + P2E_ROUND_UP(sizeof *q);
    memset(q->of, 0, entities);
    for (i = 0; i < n; i++) {
        q->state[i] = P2E_SECTOR_UNLOADED;
        q->of[records(w)[i].entity] = (uint8_t)(i + 1u);
    }
    for (i = 0; i < entities; i++) { /* parents come first */
        const int32_t parent = ((const P2eEntity *)p2e_section(s, P2E_SEC_ENTITY))[i].parent;
        if (parent >= 0 && q->of[parent]) q->of[i] = q->of[parent];
    }
}

/* Recomputes the sector's subtree at the next transform pass. */
static void touch(P2eWorld *w, uint32_t sector)
{
    memset(&w->posed[records(w)[sector].entity], 0xFF, sizeof w->posed[0]);
}

static void free_slot(struct P2eSectors *q, uint32_t sector)
{
    uint32_t slot;
    for (slot = 0; slot < q->slots; slot++)
        if (q->in_slot[slot] == sector + 1u) q->in_slot[slot] = 0;
}

static void release(P2eWorld *w, uint32_t sector)
{
    struct P2eSectors *q = w->sectors;
    const int loaded = q->state[sector] == P2E_SECTOR_LOADED;
    free_slot(q, sector);
    q->state[sector] = P2E_SECTOR_UNLOADED;
    if (!loaded) return;
    touch(w, sector);
    p2e_send(w, records(w)[sector].entity, P2E_EVENT_SECTOR_RELEASED, (int32_t)sector);
}

void p2e_sector_loaded(P2eWorld *w, uint32_t sector)
{
    struct P2eSectors *q = w->sectors;
    if (!q || sector >= q->count || q->state[sector] != P2E_SECTOR_LOADING) return;
    q->state[sector] = P2E_SECTOR_LOADED;
    p2e_sector_bounds(w, sector);
    touch(w, sector);
    p2e_update_transforms(w);
    p2e_send(w, records(w)[sector].entity, P2E_EVENT_SECTOR_LOADED, (int32_t)sector);
}

void p2e_sector_failed(P2eWorld *w, uint32_t sector)
{
    struct P2eSectors *q = w->sectors;
    if (!q || sector >= q->count || q->state[sector] != P2E_SECTOR_LOADING) return;
    free_slot(q, sector);
    q->state[sector] = P2E_SECTOR_FAILED;
}

/* Nothing of the sector needs reading: it is empty or the whole file is here. */
static int at_hand(const P2eWorld *w, uint32_t sector)
{
    const P2eSector *r = &records(w)[sector];
    return !r->group_size || (size_t)r->group_offset + r->group_size <= w->pak->size;
}

/* Marks the sectors the camera is in, or near enough to keep, and returns the
 * nearest wanted ones, at most one per slot, as a bit each. */
static uint32_t wanted(P2eWorld *w)
{
    struct P2eSectors *q = w->sectors;
    const P2eSector *r = records(w);
    const P2eCamera *camera = p2e_active_camera(w);
    float distance[P2E_MAX_SECTORS];
    uint32_t order[P2E_MAX_SECTORS], i, k, n = 0, chosen = 0;
    for (i = 0; i < q->count; i++) {
        const float *centre = w->matrices[r[i].entity].m + 12;
        float squared = 0.0f;
        int inside = 1, near = 1, wants, axis;
        if (camera) {
            const float *eye = w->matrices[camera->entity].m + 12;
            for (axis = 0; axis < 3; axis++) {
                const float away = fabsf(eye[axis] - centre[axis]);
                squared += away * away;
                if (away > r[i].half[axis]) inside = 0;
                if (away > r[i].half[axis] + r[i].margin) near = 0;
            }
        } else {
            inside = near = 0;
        }
        q->near[i] = (uint8_t)(inside || (q->near[i] && near));
        /* A disabled sector entity has no content to draw: it holds no slot. */
        wants = (q->near[i] || q->pinned[i]) && p2e_flags_enabled(w, r[i].entity);
        if (!wants) {
            if (q->state[i] == P2E_SECTOR_FAILED) q->state[i] = P2E_SECTOR_UNLOADED; /* try again next time */
            continue;
        }
        if (q->state[i] == P2E_SECTOR_FAILED) continue;
        for (k = n; k && squared < distance[k - 1u]; k--) { /* ties stay in sector order */
            distance[k] = distance[k - 1u];
            order[k] = order[k - 1u];
        }
        distance[k] = squared;
        order[k] = i;
        n++;
    }
    for (i = 0; i < n && i < q->slots; i++) chosen |= 1u << order[i];
    return chosen;
}

void p2e_sectors_update(P2eWorld *w)
{
    struct P2eSectors *q = w->sectors;
    uint32_t chosen, i, slot, fresh = 0;
    if (!q || q->show_all) return;
    chosen = wanted(w);
    for (i = 0; i < q->count; i++)
        if ((q->state[i] == P2E_SECTOR_LOADING || q->state[i] == P2E_SECTOR_LOADED) && !(chosen & (1u << i)))
            release(w, i);
    for (i = 0; i < q->count; i++) {
        if (!(chosen & (1u << i)) || q->state[i] != P2E_SECTOR_UNLOADED) continue;
        for (slot = 0; slot < q->slots && q->in_slot[slot]; slot++) {}
        if (slot == q->slots) break; /* cannot happen: no more are chosen than there are slots */
        q->in_slot[slot] = (uint8_t)(i + 1u);
        q->ticket[slot]++;
        q->state[i] = P2E_SECTOR_LOADING;
        fresh |= 1u << i;
    }
    /* With the data at hand a load takes until the following step. */
    for (i = 0; i < q->count; i++)
        if (q->state[i] == P2E_SECTOR_LOADING && !(fresh & (1u << i)) && at_hand(w, i)) p2e_sector_loaded(w, i);
}

void p2e_sectors_start(P2eWorld *w)
{
    struct P2eSectors *q = w->sectors;
    uint32_t i;
    if (!q) return;
    p2e_sectors_update(w);
    for (i = 0; i < q->count; i++)
        if (q->state[i] == P2E_SECTOR_LOADING && at_hand(w, i)) p2e_sector_loaded(w, i);
}

void p2e_sector_show_all(P2eWorld *w, int on)
{
    struct P2eSectors *q = w->sectors;
    uint32_t i;
    if (!q || q->show_all == (on != 0)) return;
    q->show_all = (uint8_t)(on != 0);
    for (i = 0; i < q->count; i++) {
        if (on ? q->state[i] == P2E_SECTOR_LOADED || !at_hand(w, i) : q->state[i] == P2E_SECTOR_UNLOADED) continue;
        q->state[i] = on ? P2E_SECTOR_LOADED : P2E_SECTOR_UNLOADED;
        if (on) p2e_sector_bounds(w, i);
        touch(w, i);
    }
    if (!on) {
        memset(q->in_slot, 0, sizeof q->in_slot);
        memset(q->near, 0, sizeof q->near);
    }
    p2e_update_transforms(w);
    if (!on) p2e_sectors_start(w);
}

uint32_t p2e_sector_count(const P2eWorld *w) { return w->sectors ? w->sectors->count : 0; }

uint32_t p2e_sector_slots(const P2eWorld *w) { return w->sectors ? w->sectors->slots : 0; }

const P2eSector *p2e_sector_record(const P2eWorld *w, uint32_t sector)
{
    return sector < p2e_sector_count(w) ? &records(w)[sector] : NULL;
}

uint32_t p2e_sector_in_slot(const P2eWorld *w, uint32_t slot, uint32_t *ticket)
{
    const struct P2eSectors *q = w->sectors;
    if (ticket) *ticket = 0;
    if (!q || slot >= q->slots || !q->in_slot[slot]) return P2E_NONE;
    if (ticket) *ticket = q->ticket[slot];
    return q->in_slot[slot] - 1u;
}

int p2e_sector_waiting(const P2eWorld *w, uint32_t slot)
{
    const uint32_t sector = p2e_sector_in_slot(w, slot, NULL);
    return sector != P2E_NONE && w->sectors->state[sector] == P2E_SECTOR_LOADING;
}

/* The sector the entity carries the component of, or P2E_NONE. */
static uint32_t sector_at(const P2eWorld *w, uint32_t entity)
{
    uint32_t i;
    for (i = 0; i < p2e_sector_count(w); i++)
        if (records(w)[i].entity == entity) return i;
    return P2E_NONE;
}

P2eSectorState p2e_sector_state(const P2eWorld *w, uint32_t entity)
{
    const uint32_t i = sector_at(w, entity);
    return i == P2E_NONE ? P2E_SECTOR_NONE : (P2eSectorState)w->sectors->state[i];
}

int p2e_sector_pin(P2eWorld *w, uint32_t entity, int pinned)
{
    const uint32_t i = sector_at(w, entity);
    if (i == P2E_NONE) return 0;
    w->sectors->pinned[i] = (uint8_t)(pinned != 0);
    return 1;
}

#else /* a script of a build without the feature still links */

P2eSectorState p2e_sector_state(const P2eWorld *w, uint32_t entity)
{
    (void)w, (void)entity;
    return P2E_SECTOR_NONE;
}

int p2e_sector_pin(P2eWorld *w, uint32_t entity, int pinned)
{
    (void)w, (void)entity, (void)pinned;
    return 0;
}

#endif
