#include "p2e_features.h"
#if P2E_FEATURE_3D
#include "vu.h"

#include <string.h>
#include <dma.h>
#include <kernel.h>
#include <timer.h>
#include <vif_registers.h>

enum { TIMEOUT = 10000000, MPG_MAX = 256 };

static qword_t chain[2][VU_CHAIN_QW] __attribute__((aligned(64)));
static unsigned segment, used, total, kicks;
static uint64_t waited;
static const char *error;

extern unsigned char draw_CodeStart[], draw_CodeEnd[];

static void wait_dma(void)
{
    uint64_t start = GetTimerSystemTime();
    if (dma_channel_wait(DMA_CHANNEL_VIF1, TIMEOUT) < 0 && !error)
        error = "VIF1 DMA timeout";
    waited += GetTimerSystemTime() - start;
}

// Terminates the filling segment, sends it and switches to the other one.
static void kick(uint32_t code0, uint32_t code1)
{
    if (error) return;
    vu_tag(&chain[segment][used++], 0, VU_TAG_END, 0, code0, code1);
    wait_dma();
    if (error) return; // the other segment may still be in flight
    FlushCache(0); // the segment and anything it references
    if (dma_channel_send_chain(DMA_CHANNEL_VIF1, chain[segment], 0,
                               DMA_FLAG_TRANSFERTAG, 0) < 0) {
        error = "VIF1 chain failed";
        return;
    }
    total += used;
    ++kicks;
    segment ^= 1;
    used = 0;
}

// Kicks the segment if `qwc` quadwords and the END tag do not fit in it.
static void reserve(unsigned qwc)
{
    if (qwc >= VU_CHAIN_QW) {
        error = "VIF1 chain item too large";
        return;
    }
    if (used + qwc >= VU_CHAIN_QW) kick(VIF_NOP, VIF_NOP);
}

qword_t *vu_space(unsigned qwc)
{
    if (!error) reserve(qwc);
    return error ? NULL : &chain[segment][used];
}

void vu_commit(const qword_t *end)
{
    used = end - chain[segment];
}

qword_t *vu_data(unsigned qwc, uint32_t code0, uint32_t code1)
{
    qword_t *q = vu_space(qwc < VU_CHAIN_QW ? qwc + 1 : VU_CHAIN_QW);
    if (!q) return NULL;
    vu_tag(q, qwc, VU_TAG_CNT, 0, code0, code1);
    used += qwc + 1;
    return q + 1;
}

void vu_call(const qword_t *list, unsigned qwc)
{
    qword_t *q = vu_space(1);
    if (!q) return;
    vu_tag(q, 0, VU_TAG_CALL, list, VIF_NOP, VIF_NOP);
    ++used;
    total += qwc;
}

void vu_begin(void)
{
    used = total = kicks = 0;
    waited = 0;
}

uint64_t vu_waited(void)
{
    return waited;
}

const char *vu_end(VuChainStats *stats)
{
    // MARK is a completion token behind the VIF fence. It must differ from the
    // current value, or an earlier frame could release us.
    unsigned token = (VIF1_MARK + 1) & 0xffff;
    kick(VIF_FLUSHA, 0x07000000u | token);
    if (!error) wait_dma();
    uint64_t start = GetTimerSystemTime();
    int n = TIMEOUT;
    while (!error && (VIF1_MARK & 0xffff) != token)
        if (!--n) error = "VU1 completion timeout";
    waited += GetTimerSystemTime() - start;
    if (stats) *stats = (VuChainStats){total, kicks, waited};
    return error;
}

const uint32_t *vu_memory(unsigned address)
{
    return (const uint32_t *)(0x1100c000u + address * 16);
}

const char *vu_init(void)
{
    if (dma_channel_initialize(DMA_CHANNEL_VIF1, NULL, 0) < 0)
        return "VIF1 initialization failed";
#ifndef P2E_EE_ONLY
    unsigned bytes = (uintptr_t)draw_CodeEnd - (uintptr_t)draw_CodeStart;
    if (!bytes || bytes % 8 || bytes > 2048 * 8) return "Invalid VU1 microprogram size";
    vu_begin();
    for (unsigned at = 0; at < bytes / 8 && !error;) {
        unsigned n = bytes / 8 - at;
        if (n > MPG_MAX) n = MPG_MAX;
        unsigned qwc = (n + 1) / 2;
        // The MPG code is the last word of the tag, so the program data starts
        // on a 64-bit boundary. NUM 0 means 256.
        qword_t *q = vu_data(qwc, VIF_NOP, 0x4a000000u | ((n & 255) << 16) | at);
        if (!q) return error;
        memset(q, 0, qwc * 16);
        memcpy(q, draw_CodeStart + at * 8, n * 8);
        at += n;
    }
    return vu_end(NULL);
#else
    return NULL;
#endif
}
#endif
