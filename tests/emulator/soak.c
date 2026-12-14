// Only the soak test links these wrappers. Use the normal frame loop,
// scene loader, card, renderer and music service throughout.
#include "p2e/runtime.h"
#include "p2e/save.h"
#include <kernel.h>
#include <stdio.h>

s32 __real_CreateSema(ee_sema_t *);
s32 __real_DeleteSema(s32);
s32 __wrap_CreateSema(ee_sema_t *);
s32 __wrap_DeleteSema(s32);
void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __wrap_p2e_world_update(P2eWorld *, float, const P2eInput *);

static unsigned created, deleted;
s32 __wrap_CreateSema(ee_sema_t *s)
{
    int id = __real_CreateSema(s);
    if (id >= 0) ++created;
    return id;
}

s32 __wrap_DeleteSema(s32 id)
{
    int result = __real_DeleteSema(id);
    if (result >= 0) ++deleted;
    return result;
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    static unsigned updates;
    static uint32_t entries[6];
    // B keeps the stream, C replaces it, C restarts, D plays resident
    // music, E stops, A starts streaming again.
    static const unsigned route[] = {2, 3, 3, 4, 5, 1};
    enum { STEP = 15, CYCLE = STEP * 6, WALK = CYCLE * SOAK_CYCLES };
    __real_p2e_world_update(w, dt, pad);
    if (!updates) {
        for (unsigned i = 0; i < w->pak->header->asset_count; ++i) {
            if (w->pak->entries[i].type != P2E_ASSET_SCENE) continue;
            const P2eSceneHeader *s = p2e_pak_blob(w->pak, i);
            if (s->clear_color[0] < 6) entries[s->clear_color[0]] = i;
        }
    }
    ++updates;
    if (updates <= WALK) {
        if (updates % (CYCLE * 4) == 7) w->game->request = P2E_REQUEST_SAVE;
        if (updates % STEP == 0) w->next_scene = entries[route[(updates / STEP - 1) % 6]];
    }
    if (updates % CYCLE == 1)
        printf("P2E soak updates=%u created=%u deleted=%u\n", updates, created, deleted);
    if (updates == WALK + 1) printf("P2E soak idle\n");
    if (updates == WALK + 1 + 60 * SOAK_IDLE) printf("P2E soak done\n");
}
