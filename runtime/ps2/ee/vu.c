#include "vu.h"

#include <string.h>
#include <math.h>
#include <dma.h>
#include <gif_tags.h>
#include <vif_codes.h>
#include <vif_registers.h>

// One VIF packet in flight. Wait for FLUSHA before another PATH3 submission.
// QW 0..152 input, 160..376 output in VU1 data memory (inside.vcl).
enum { MAX = P2E_MAX_BATCH_VERTICES, HEADER = 9, TIMEOUT = 10000000 };
P2E_STATIC_ASSERT(vu_slot, HEADER + 2 * MAX <= 160 && 161 + 3 * MAX <= 1024);
static qword_t vif[1 + HEADER + 2 * MAX + 1] __attribute__((aligned(64)));
extern unsigned char inside_CodeStart[], inside_CodeEnd[];

typedef struct {
    float lo[3], hi[3];
    int valid;
} Bounds;
static Bounds bounds[P2E_MAX_ASSETS];

static const char *submit(unsigned n)
{
    // MARK acts as a completion token after the VIF fence. Pick a different
    // value from the current one so a previous submission cannot release us.
    unsigned token = (VIF1_MARK + 1) & 0xffff;
    vif[n-1].sw[2] = VIF_CODE(token, 0, VIF_CMD_MARK, 0);
    if (dma_channel_send_normal(DMA_CHANNEL_VIF1, vif, n, 0, 0) < 0 ||
        dma_channel_wait(DMA_CHANNEL_VIF1, TIMEOUT) < 0)
        return "VIF1 DMA timeout";
    for (int i = 0; i < TIMEOUT; ++i)
        if ((VIF1_MARK & 0xffff) == token) return NULL;
    return "VU1 completion timeout";
}

// Derive bounds from the validated stream. A bad authored radius must never
// bypass clipping. The packed STQ path requires the cooker's UV.z = 1.
static void measure(Bounds *b, const P2eMeshHeader *h)
{
    const uint8_t *base = (const uint8_t *)h;
    const float *p = (const float *)(base + h->position_offset);
    const float *uv = (const float *)(base + h->uv_offset);
    if (!h->vertex_count) return;
    for (unsigned i = 0; i < h->vertex_count; ++i, p += 4, uv += 4) {
        if (uv[2] != 1.0f) return;
        for (int k = 0; k < 3; ++k) {
            if (!i || p[k] < b->lo[k]) b->lo[k] = p[k];
            if (!i || p[k] > b->hi[k]) b->hi[k] = p[k];
        }
    }
    b->valid = 1;
}

const char *vu_init(const P2ePak *pak)
{
#ifdef P2E_EE_ONLY
    (void)pak;
    (void)measure;
    return NULL;
#else
    for (unsigned i = 0; i < pak->header->asset_count; ++i)
        if (pak->entries[i].type == P2E_ASSET_MESH)
            measure(&bounds[i], p2e_pak_blob(pak, i));

    unsigned bytes = (uintptr_t)inside_CodeEnd - (uintptr_t)inside_CodeStart;
    if (!bytes || bytes % 16 || bytes > 256 * 8 || bytes > sizeof vif - 32)
        return "Invalid VU1 microprogram size";
    if (dma_channel_initialize(DMA_CHANNEL_VIF1, NULL, 0) < 0)
        return "VIF1 initialization failed";
    unsigned qwc = bytes / 16;
    memset(vif, 0, sizeof vif);
    vif[0].sw[3] = VIF_CODE(0, bytes / 8, VIF_CMD_MPG, 0);
    memcpy(vif + 1, inside_CodeStart, bytes);
    vif[qwc + 1].sw[1] = VIF_CODE(0, 0, VIF_CMD_FLUSHA, 0);
    return submit(qwc + 2);
#endif
}

int vu_inside(uint32_t mesh, const P2eMat4 *mvp)
{
    const Bounds *b = &bounds[mesh];
    if (!b->valid) return 0;
    const float *m = mvp->m;
    for (int corner = 0; corner < 8; ++corner) {
        float x = (corner & 1) ? b->hi[0] : b->lo[0];
        float y = (corner & 2) ? b->hi[1] : b->lo[1];
        float z = (corner & 4) ? b->hi[2] : b->lo[2];
        float w = m[3]*x + m[7]*y + m[11]*z + m[15];
        if (w <= 1e-5f) return 0;
        for (int k = 0; k < 3; ++k) {
            float a = m[k]*x + m[4+k]*y + m[8+k]*z + m[12+k];
            if (fabsf(a) >= w * 0.99999f) return 0;
        }
    }
    return 1;
}

const char *vu_batch(const P2eMat4 *mvp, const float *position, const float *uv,
                     unsigned count, uint32_t tint)
{
    if (!count || count > MAX || count % 3) return "Invalid VU1 batch";
    const unsigned payload = HEADER + 2 * count;
    const float viewport[8] = {
        320*16, -224*16, -32767.5f, 0,
        (2048+320)*16-7.5f, (2048+224)*16-7.5f, 32768, 0
    };
    vif[0].sw[0] = VIF_CODE(0x0101, 0, VIF_CMD_STCYCL, 0);
    vif[0].sw[1] = VIF_CODE(0, 0, VIF_CMD_STMOD, 0);
    vif[0].sw[2] = 0;
    vif[0].sw[3] = VIF_CODE(0, payload, 0x6c, 0); // UNPACK V4_32
    memcpy(vif + 1, mvp->m, 64);
    memcpy(vif + 5, viewport, 32);
    for (int k = 0; k < 4; ++k) vif[7].sw[k] = (tint >> (8*k)) & 255;
    vif[8].sw[0] = count;
    vif[9].dw[0] = GIF_SET_TAG(count, 1, 0, 0, GIF_FLG_PACKED, 3);
    vif[9].dw[1] = GIF_REG_ST | (GIF_REG_RGBAQ << 4) | (GIF_REG_XYZ2 << 8);
    memcpy(vif + 10, position, count * 16);
    memcpy(vif + 10 + count, uv, count * 16);
    vif[payload + 1].sw[0] = VIF_CODE(0, 0, VIF_CMD_MSCAL, 0);
    vif[payload + 1].sw[1] = VIF_CODE(0, 0, VIF_CMD_FLUSHA, 0);
    vif[payload + 1].sw[3] = 0;
    return submit(payload + 2);
}
