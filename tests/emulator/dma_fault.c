// Fail a wait after the real channel has drained. The runtime must act as
// though it were still active. Track all subsequent submissions and writes.
#include "mesh.h"
#include "renderer.h"
#include <dma.h>
#include <stdio.h>
#include <string.h>

static int mode, failed, kicks;
static const void *active;
static qword_t snapshot[VU_CHAIN_QW] __attribute__((aligned(64)));

int __real_dma_channel_wait(int channel, int timeout);
int __wrap_dma_channel_wait(int channel, int timeout)
{
    int result = __real_dma_channel_wait(channel, timeout);
    if (failed) { printf("P2E illegal wait\n"); return -1; }
    if ((mode == 'G' && channel == DMA_CHANNEL_GIF) ||
        (mode == 'V' && channel == DMA_CHANNEL_VIF1 && kicks == 1)) {
        if (active) memcpy(snapshot, active, sizeof snapshot);
        printf("P2E injected DMA wait failure kicks=%d\n", kicks);
        failed = 1;
        return -1;
    }
    return result;
}

int __real_dma_channel_send_chain(int channel, void *data, int qwc, int flags, int spr);
int __wrap_dma_channel_send_chain(int channel, void *data, int qwc, int flags, int spr)
{
    if (failed) printf("P2E illegal kick\n");
    if (mode && channel == DMA_CHANNEL_VIF1) {
        active = data;
        ++kicks;
    }
    return __real_dma_channel_send_chain(channel, data, qwc, flags, spr);
}

void __real_mesh_draw(const MeshTargets *, const P2eMeshDraw *);
void __wrap_mesh_draw(const MeshTargets *targets, const P2eMeshDraw *draw)
{
    if (failed) printf("P2E illegal mesh\n");
    // Cross two segment boundaries inside mesh submission, before vu_end.
    for (int i = 0; i < 2000 && !failed; ++i) __real_mesh_draw(targets, draw);
    if (failed && mode == 'V') {
        int blocked = !vu_space(1);
        printf("P2E blocked space=%d data=%d\n", blocked, !vu_data(1, 0, 0));
        vu_call(snapshot, 1);
    }
}

const char *__real_renderer_frame(const P2eWorld *, RenderStats *);
const char *__wrap_renderer_frame(const P2eWorld *world, RenderStats *stats)
{
    mode = world->pak->header->title[0];
    const char *error = __real_renderer_frame(world, stats);
    if (active) printf("P2E active unchanged=%d\n", !memcmp(active, snapshot, sizeof snapshot));
    return error;
}
