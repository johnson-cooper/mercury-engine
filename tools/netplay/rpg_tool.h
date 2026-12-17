/* The state lines the co-op server and its clients must agree on, written by
 * both after the same tick. */
#ifndef P2E_NETPLAY_RPG_TOOL_H
#define P2E_NETPLAY_RPG_TOOL_H

#include <math.h>
#include <stdio.h>

#include "p2e/netparty.h"

/* What a client's views show and hide for itself: not part of the state. */
static inline int rpg_view_owned(const P2eWorld *w, uint32_t entity)
{
    return p2e_has_tag(w, entity, p2e_hash("you-1")) || p2e_has_tag(w, entity, p2e_hash("you-2")) ||
           p2e_has_tag(w, entity, p2e_hash("pick-1")) || p2e_has_tag(w, entity, p2e_hash("pick-2"));
}

/* Every entity as the wire carries it: shown or not, and where if shown. */
static inline uint64_t rpg_entity_hash(const P2eWorld *w, unsigned *shown)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    uint32_t i;
    unsigned k, count = 0;
    for (i = 0; i < p2e_entity_count(w); ++i) {
        const P2eEntity *e = &w->entities[i];
        int32_t fields[3] = {0, 0, 0};
        if (rpg_view_owned(w, i)) continue;
        if (p2e_enabled(w, i)) {
            fields[0] = 1;
            fields[1] = (int32_t)floorf(e->position[0] * 4.0f + 0.5f);
            fields[2] = (int32_t)floorf(e->position[1] * 4.0f + 0.5f);
            ++count;
        }
        for (k = 0; k < sizeof fields; ++k) hash = (hash ^ ((const uint8_t *)fields)[k]) * UINT64_C(1099511628211);
    }
    if (shown) *shown = count;
    return hash;
}

static inline void rpg_write_state(FILE *out, uint32_t tick, const P2eWorld *w, const P2eGame *game)
{
    const P2eData *data = &w->pak->game_data;
    const uint64_t scene = w->pak->entries[w->scene_entry].asset_id;
    unsigned i, shown = 0;
    const uint64_t hash = rpg_entity_hash(w, &shown);
    fprintf(out, "final tick %lu scene %08lx%08lx\n", (unsigned long)tick, (unsigned long)(scene >> 32),
            (unsigned long)(scene & 0xffffffffu));
    fprintf(out, "vars");
    for (i = 0; i < P2E_NET_PARTY_VARS; ++i) fprintf(out, " %ld", (long)game->var[i]);
    fprintf(out, "\nitems");
    for (i = 0; data->header && i < data->header->items; ++i) fprintf(out, " %u", game->inventory[i]);
    fprintf(out, "\nquests");
    for (i = 0; data->header && i < data->header->quests; ++i) fprintf(out, " %u", game->stages[i]);
    fprintf(out, "\nequipped %u %u %u\n", game->equipped[0], game->equipped[1], game->equipped[2]);
    fprintf(out, "dialogue %u node %u\n", w->dialogue, w->dialogue ? w->dialogue_node : 0u);
    fprintf(out, "entities shown %u hash %08lx%08lx\n", shown, (unsigned long)(hash >> 32),
            (unsigned long)(hash & 0xffffffffu));
}

#endif
