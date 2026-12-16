// Test-only wrappers. Select the case by the first letter of the fixture's
// title so that each cold boot exercises exactly the same ELF.
#include "audio.h"
#include "p2e/save.h"
#include <libmc.h>
#include <kernel.h>
#include <loadfile.h>
#include <stdio.h>
#include <string.h>
#include "p2audio_irx.h"

extern int fault_reads;
static char mode;
const char *__real_audio_init(const P2ePak *, const char *);
const char *__wrap_audio_init(const P2ePak *, const char *);
int __real_SifExecModuleBuffer(void *, u32, u32, const char *, int *);
int __wrap_SifExecModuleBuffer(void *, u32, u32, const char *, int *);
int __real_mcWrite(int, const void *, int);
int __wrap_mcWrite(int, const void *, int);
void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __wrap_p2e_world_update(P2eWorld *, float, const P2eInput *);

const char *__wrap_audio_init(const P2ePak *pak, const char *path)
{
    mode = pak->header->title[0];
    return __real_audio_init(pak, path);
}

int __wrap_SifExecModuleBuffer(void *data, u32 size, u32 n, const char *args, int *result)
{
    if (mode == 'A' && data == p2audio_irx) return -1;
    return __real_SifExecModuleBuffer(data, size, n, args, result);
}

int __wrap_mcWrite(int fd, const void *data, int size)
{
    static unsigned writes;
    // Leave the same 144-byte prefix checked by recovery.mjs across schemas.
    // Browser files also use mcWrite, so count only save envelopes.
    if (mode == 'S' && size > 144 && !memcmp(data, "P2SV", 4) && ++writes == 2) {
        size = 144;
        printf("P2E injected short write bytes=%d\n", size);
    }
    return __real_mcWrite(fd, data, size);
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    static unsigned tick;
    __real_p2e_world_update(w, dt, pad);
    ++tick;
    // Hold the displayed frame for slow window capture after two heartbeats.
    if (tick == 125 && (mode == 'A' || mode == 'S')) {
        printf("P2E capture warning\n");
        for (;;) SleepThread();
    }
    if (mode == 'S') {
        if (tick == 10 || tick == 90) {
            w->game->var[0] = tick;
            w->game->request = P2E_REQUEST_SAVE;
        }
        if (tick == 100) w->game->request = P2E_REQUEST_LOAD;
        if (tick == 110) printf("P2E restored value=%d\n", (int)w->game->var[0]);
    } else if (tick == 20) {
        fault_reads = mode == 'G' ? 3 : mode == 'R' ? 2 : 0;
        for (unsigned i = 0; i < w->pak->header->asset_count; ++i) {
            if (w->pak->entries[i].type != P2E_ASSET_SCENE) continue;
            const P2eSceneHeader *scene = p2e_pak_blob(w->pak, i);
            if (scene->clear_color[0] == 3) w->next_scene = i;
        }
    }
}
