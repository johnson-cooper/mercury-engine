#include "p2e/lagcomp.h"
#include "p2e/netgame.h"

#include <math.h>
#include <string.h>

P2E_STATIC_ASSERT(lag_history, (P2E_LAG_HISTORY & (P2E_LAG_HISTORY - 1u)) == 0 &&
                                   P2E_LAG_HISTORY > P2E_LAG_LIMIT_TICKS + 2u * P2E_NETGAME_SNAPSHOT_TICKS);
P2E_STATIC_ASSERT(lag_sent, (P2E_LAG_SENT & (P2E_LAG_SENT - 1u)) == 0 && P2E_LAG_SENT <= 32u);

#define HALF UINT32_C(0x80000000)
/* Units a box may move in a tick and still be the same one moving. */
#define JUMP 1.0f

void p2e_lag_reset(P2eLagComp *lag)
{
    memset(lag->record, 0, sizeof lag->record);
    lag->count = 0;
    lag->newest = 0;
}

static const P2eLagRecord *record_of(const P2eLagComp *lag, uint32_t tick)
{
    const P2eLagRecord *r = &lag->record[tick & (P2E_LAG_HISTORY - 1u)];
    return r->count && r->tick == tick ? r : NULL;
}

/* Whether the box at `lo`..`hi` is not the one of `before` moved a little. */
static int another(const P2eLagBox *before, const float lo[3], const float hi[3])
{
    int k;
    if (!before->present) return 1;
    for (k = 0; k < 3; k++)
        if (fabsf((lo[k] + hi[k]) - (before->lo[k] + before->hi[k])) > 2.0f * JUMP) return 1;
    return 0;
}

/* Boxes a shot could meet now that are not followed yet. */
static void follow(P2eLagComp *lag, const P2eWorld *w)
{
    const uint32_t total = p2e_shot_boxes(w);
    uint32_t b, i, omitted = 0;
    for (b = 0; b < total && b <= UINT16_MAX; b++) {
        float lo[3], hi[3];
        uint32_t entity;
        if (!p2e_shot_box(w, b, lo, hi, &entity)) continue;
        for (i = 0; i < lag->count && lag->box[i] != b; i++) {}
        if (i < lag->count) continue;
        if (lag->count < P2E_LAG_BOXES) lag->box[lag->count++] = (uint16_t)b;
        else ++omitted;
    }
    if (omitted > lag->stats.omitted) lag->stats.omitted = omitted;
}

void p2e_lag_record(P2eLagComp *lag, const P2eWorld *w, uint32_t next_tick)
{
    const P2eLagRecord *before = record_of(lag, next_tick - 1u);
    P2eLagRecord *r = &lag->record[next_tick & (P2E_LAG_HISTORY - 1u)];
    uint32_t i;
    follow(lag, w);
    for (i = 0; i < lag->count; i++) {
        P2eLagBox *box = &r->box[i];
        const int known = before && i < before->count;
        uint16_t life = known ? before->box[i].life : 0;
        uint32_t entity;
        float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
        const int present = p2e_shot_box(w, lag->box[i], lo, hi, &entity);
        if (present && known && another(&before->box[i], lo, hi)) ++life;
        box->present = (uint8_t)present;
        box->life = life;
        memcpy(box->lo, lo, sizeof lo);
        memcpy(box->hi, hi, sizeof hi);
    }
    r->tick = next_tick;
    r->count = lag->count;
    lag->newest = next_tick;
}

void p2e_lag_sent(P2eLagComp *lag, unsigned slot, uint32_t sequence, uint32_t next_tick)
{
    const uint32_t at = sequence & (P2E_LAG_SENT - 1u);
    if (slot >= P2E_ACTOR_SLOTS) return;
    lag->sent_sequence[slot][at] = sequence;
    lag->sent_tick[slot][at] = next_tick;
    lag->sent_known[slot] |= UINT32_C(1) << at;
}

uint8_t p2e_lag_claim(const P2eLagComp *lag, unsigned slot, const P2eNetInput *input, const P2eNetWindow *ack)
{
    uint32_t at, acked, seen, behind;
    if (slot >= P2E_ACTOR_SLOTS || !input->view_lag || !ack || !ack->valid) return 0;
    at = ack->newest & (P2E_LAG_SENT - 1u);
    if (!((lag->sent_known[slot] >> at) & 1u) || lag->sent_sequence[slot][at] != ack->newest) return 0;
    acked = lag->sent_tick[slot][at];
    seen = input->newest_tick - input->view_lag;
    if (seen - acked < HALF && seen != acked) seen = acked;
    else if (acked - seen < HALF && acked - seen > P2E_LAG_SLACK_TICKS) seen = acked - P2E_LAG_SLACK_TICKS;
    behind = input->newest_tick - seen;
    if (behind >= HALF) return 0;
    return (uint8_t)(behind > UINT8_MAX ? UINT8_MAX : behind);
}

typedef struct Posed {
    const P2eLagComp *lag;
    const P2eWorld *world;
    const P2eLagRecord *from, *to, *latest;
    float fraction;
} Posed;

static int pose(void *context, uint32_t box, uint32_t entity, float lo[3], float hi[3], int present)
{
    const Posed *p = (const Posed *)context;
    const P2eLagBox *from, *to;
    uint16_t life;
    uint32_t i;
    int k;
    for (i = 0; i < p->from->count && p->lag->box[i] != box; i++) {}
    if (i == p->from->count) return present; /* not followed: as it is */
    from = &p->from->box[i];
    if (!from->present) return 0;
    /* Nobody is hit who is not there now; what only blocked still does. */
    if (!present && (box >= p->world->scene->section[P2E_SEC_COLLIDER].count || p2e_health(p->world, entity)))
        return 0;
    /* A living target must still be the one that was seen. */
    if (p2e_health(p->world, entity)) {
        if (!p->latest || i >= p->latest->count) return 0;
        life = p->latest->box[i].life;
        if (present && another(&p->latest->box[i], lo, hi)) ++life;
        if (life != from->life) return 0;
    }
    to = p->to && i < p->to->count ? &p->to->box[i] : NULL;
    if (to && (!to->present || to->life != from->life)) to = NULL;
    for (k = 0; k < 3; k++) {
        lo[k] = to ? from->lo[k] + (to->lo[k] - from->lo[k]) * p->fraction : from->lo[k];
        hi[k] = to ? from->hi[k] + (to->hi[k] - from->hi[k]) * p->fraction : from->hi[k];
    }
    return 1;
}

P2eQueryResult p2e_lag_hitscan(P2eLagComp *lag, const P2eWorld *w, uint32_t tick, uint32_t behind,
                               const float origin[3], const float direction[3], float reach, uint32_t ignore,
                               P2eShot *shot)
{
    Posed p = {0};
    uint32_t seen, base;
    ++lag->stats.shots;
    if (behind > P2E_LAG_LIMIT_TICKS) {
        behind = P2E_LAG_LIMIT_TICKS;
        ++lag->stats.limited;
    }
    if (!behind || lag->off) return p2e_hitscan(w, origin, direction, reach, ignore, shot);
    seen = tick - behind;
    base = seen - seen % P2E_NETGAME_SNAPSHOT_TICKS;
    p.lag = lag;
    p.world = w;
    p.from = record_of(lag, base);
    if (!p.from) return p2e_hitscan(w, origin, direction, reach, ignore, shot);
    p.to = record_of(lag, base + P2E_NETGAME_SNAPSHOT_TICKS);
    p.latest = record_of(lag, lag->newest);
    p.fraction = (float)(seen - base) / (float)P2E_NETGAME_SNAPSHOT_TICKS;
    ++lag->stats.rewound;
    if (behind > lag->stats.most_ticks) lag->stats.most_ticks = behind;
    return p2e_hitscan_posed(w, origin, direction, reach, ignore, pose, &p, shot);
}
