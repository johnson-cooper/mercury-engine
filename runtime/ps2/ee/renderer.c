#include "crash.h"
#include "renderer.h"
#include "sectors.h"
#include "p2e_features.h"
#include <packet2_types.h>
#if P2E_FEATURE_3D
#include "mesh.h"
#endif
#include "profile.h"

#include <stdio.h>

#include <math.h>
#include <string.h>
#include <timer.h>
#include <dma.h>
#include <graph.h>
#include <gs_gp.h>
#include <gs_psm.h>
#include <gs_privileged.h>
#include <gif_tags.h>

enum {
    WIDTH = P2E_CANVAS_WIDTH, HEIGHT = P2E_CANVAS_HEIGHT, TIMEOUT = 10000000,
    PACKET_QW = 4096,
    // GS coordinates of the canvas origin. The canvas is centred on 2048 so the
    // 3D guard band reaches equally far on every side.
    ORIGIN_X = (2048 - WIDTH / 2) * 16, ORIGIN_Y = (2048 - HEIGHT / 2) * 16,
    COLOR_PAGES = WIDTH / 64 * (HEIGHT / 32),
    Z_PAGE = 2 * COLOR_PAGES, TEX_PAGE = Z_PAGE + WIDTH / 64 * (HEIGHT / 64)
};

typedef struct {
    float x, y, z, w, u, v;
} Vertex;

static qword_t packet[PACKET_QW] __attribute__((aligned(64)));
static unsigned count, ad_count;
static u64 tex0[P2E_MAX_ASSETS];
static unsigned texture_bytes, clut_bytes, back;
static uint32_t resident_scene = P2E_NONE;
#if P2E_FEATURE_SECTORS
static unsigned slot_page, slot_pages; // the first sector slot's page; pages of each
#endif
#if P2E_PROFILE
static unsigned pending_upload, frames_started; // uploads between frames
#endif
static const char *error;
static RenderStats *stats;
#if P2E_FEATURE_3D
static MeshStats meshes;
static MeshTargets targets;
static int in_3d;
static unsigned frames;
#endif
static uint32_t bound_texture, overlay_prim, quad_tint;

static void send_packet(unsigned size)
{
    if (stats) stats->gif_qw += size;
    if (dma_channel_send_normal(DMA_CHANNEL_GIF, packet, size, 0, 0) < 0) {
        error = "GIF DMA timeout";
        return;
    }
#if P2E_PROFILE
    u64 start = GetTimerSystemTime();
#endif
    if (dma_channel_wait(DMA_CHANNEL_GIF, TIMEOUT) < 0) error = "GIF DMA timeout";
#if P2E_PROFILE
    present_time(PROFILE_GIF, GetTimerSystemTime() - start);
#endif
}

// Mix packed A+D runs and sprite REGLISTs in a single PATH3 transfer.
static void end_ad(void)
{
    if (!ad_count) return;
    qword_t *tag = packet + count - ad_count - 1;
    tag->dw[0] = GIF_SET_TAG(ad_count, 1, 0, 0, GIF_FLG_PACKED, 1);
    tag->dw[1] = GIF_REG_AD;
    ad_count = 0;
}

static void flush(void)
{
    if (!count || error) return;
    end_ad();
    send_packet(count);
    count = 0;
}

static int reserve(unsigned n)
{
    if (n >= PACKET_QW) error = "GIF packet too large";
    if (count + n >= PACKET_QW) flush(); // one extra QW for a new A+D tag
    return !error;
}

static void reg(unsigned address, u64 value)
{
    if (!ad_count) ++count;
    ++ad_count;
    packet[count].dw[0] = value;
    packet[count++].dw[1] = address;
}

static int wait_event(u64 mask)
{
    for (int n = TIMEOUT; n > 0; --n) {
        if (*GS_REG_CSR & mask) {
            *GS_REG_CSR = mask;
            return 1;
        }
    }
    return 0;
}

static void finish(void)
{
    if (!reserve(1)) return;
    *GS_REG_CSR = 2;
    reg(GS_REG_FINISH, 0);
    flush();
    u64 start = GetTimerSystemTime();
    if (!error && !wait_event(2)) error = "GS FINISH timeout";
    u64 ticks = GetTimerSystemTime() - start;
    if (stats) stats->finish_ticks += ticks;
#if P2E_PROFILE
    present_time(PROFILE_FINISH, ticks);
#endif
}

static unsigned exponent(unsigned dimension)
{
    unsigned n = 0;
    while ((1u << n) < dimension) ++n;
    return n;
}

static void transfer(unsigned block, unsigned stride, unsigned psm, unsigned width,
                     unsigned height, const uint8_t *src, unsigned left)
{
    if (!reserve(4)) return;
    reg(GS_REG_BITBLTBUF, GS_SET_BITBLTBUF(0, 0, 0, block, stride, psm));
    reg(GS_REG_TRXPOS, 0);
    reg(GS_REG_TRXREG, GS_SET_TRXREG(width, height));
    reg(GS_REG_TRXDIR, 0);
    flush();

#if P2E_PROFILE
    if (stats) stats->upload_bytes += left;
    else pending_upload += left;
#endif
    while (left && !error) {
        unsigned bytes = left > (PACKET_QW - 1) * 16 ? (PACKET_QW - 1) * 16 : left;
        unsigned qwc = (bytes + 15) / 16;
        packet[0].dw[0] = GIF_SET_TAG(qwc, 1, 0, 0, GIF_FLG_IMAGE, 0);
        packet[0].dw[1] = 0;
        if (bytes % 16) memset(&packet[qwc], 0, 16);
        memcpy(packet + 1, src, bytes);
        send_packet(qwc + 1);
        left -= bytes;
        src += bytes;
    }
}

static void upload(unsigned index, const P2eTextureHeader *t, unsigned page, unsigned clut)
{
    const uint8_t *base = (const uint8_t *)t;
    unsigned psm = t->psm, entries = P2E_CLUT_ENTRIES(psm);
    // Both TBW and DBW are in 64-texel units. An indexed page spans two,
    // even for an 8x8 image. Only the transfer rectangle uses the true width.
    unsigned stride = (t->width + 63) / 64;
    if (entries) stride = (stride + 1) & ~1u;
    transfer(page * 32, stride, psm, t->width, t->height, base + t->pixel_offset, t->pixel_size);
    if (entries) {
        const uint8_t *colors = base + t->clut_offset;
        if (psm == P2E_PSMT8) {
            // CSM1 exchanges the middle two groups of eight in each 32.
            uint8_t reordered[256 * 4];
            for (unsigned i = 0; i < 256; i += 8) {
                unsigned source = ((i >> 3) ^ (i >> 4)) & 1 ? i ^ 24 : i;
                memcpy(reordered + i * 4, colors + source * 4, 8 * 4);
            }
            transfer(clut, 1, GS_PSM_32, 16, 16, reordered, sizeof reordered);
        } else {
            transfer(clut, 1, GS_PSM_32, 8, 2, colors, 16 * 4);
        }
    }
    // Reload the shared CLUT on every indexed bind (CLD=1), including
    // switches between DIRECT mesh state and PATH3 sprite state.
    tex0[index] = GS_SET_TEX0(page * 32, stride, psm, exponent(t->width), exponent(t->height),
                              1, 0, clut, GS_PSM_32, 0, 0, entries != 0);
}

// Only the textures the scene draws with are in GS memory. Whole pages each,
// then the palettes packed into pages of their own.
const char *renderer_scene(const P2ePak *data, uint32_t scene)
{
    static uint8_t used[P2E_MAX_ASSETS];
    static char message[128];
#if P2E_FEATURE_3D
    // The mesh bounds decide culling and clipping: check what has just arrived.
    const char *failure = mesh_init(data);
    if (failure) return failure;
#endif
    if (scene == resident_scene) return NULL;

    p2e_pak_scene_textures(data, scene, used);
    unsigned pages = 0, blocks = 0, large_blocks = 0, textures = 0;
    for (unsigned i = 0; i < data->header->asset_count; ++i) {
        if (!used[i]) continue;
        const P2eTextureHeader *t = p2e_pak_blob(data, i);
        if (!t) return "A texture of the scene is not loaded";
        ++textures;
        pages += P2E_TEXTURE_PAGES(t->psm, t->width, t->height);
        blocks += P2E_CLUT_BLOCKS(t->psm);
        if (t->psm == P2E_PSMT8) large_blocks += P2E_CLUT_BLOCKS(t->psm);
    }
    unsigned need = pages * P2E_PAGE_BYTES + P2E_CLUT_BYTES(blocks);
#if P2E_FEATURE_SECTORS
    // Each sector slot is as large as the sector that needs most.
    const P2eSceneHeader *header = p2e_pak_blob(data, scene);
    const P2eSector *sectors =
        (const P2eSector *)((const uint8_t *)header + header->section[P2E_SEC_SECTOR].offset);
    unsigned each = 0;
    for (unsigned k = 0; k < header->section[P2E_SEC_SECTOR].count; ++k) {
        unsigned n = sectors[k].texture_pages + P2E_CLUT_BYTES(sectors[k].clut_blocks) / P2E_PAGE_BYTES;
        if (n > each) each = n;
    }
    need += header->sector_slots * each * P2E_PAGE_BYTES;
#endif
    if (need > (512 - TEX_PAGE) * P2E_PAGE_BYTES) {
        snprintf(message, sizeof message,
                 "Scene %u textures need %u KiB of GS memory, %u KiB are free", (unsigned)scene,
                 need / 1024, (512 - TEX_PAGE) * P2E_PAGE_BYTES / 1024);
        return message;
    }

    // The GS may still be reading the old set: wait for it before overwriting.
    finish();
    memset(tex0, 0, sizeof tex0);
    bound_texture = P2E_NONE;
    // Put all four-block palettes first so each starts on a four-block
    // boundary without wasting space between the two palette sizes.
    unsigned page = TEX_PAGE, large = (page + pages) * 32, small = large + large_blocks;
    for (unsigned i = 0; i < data->header->asset_count && !error; ++i) {
        if (!used[i]) continue;
        const P2eTextureHeader *t = p2e_pak_blob(data, i);
        unsigned clut = 0;
        if (t->psm != P2E_PSMCT32) {
            unsigned *cursor = t->psm == P2E_PSMT8 ? &large : &small;
            clut = *cursor;
            *cursor += P2E_CLUT_BLOCKS(t->psm);
        }
        upload(i, t, page, clut);
        if (!error) crash.asset = i;
        page += P2E_TEXTURE_PAGES(t->psm, t->width, t->height);
    }
    if (reserve(1)) reg(GS_REG_TEXFLUSH, 0);
    finish();
    if (error) return error;
    texture_bytes = pages * P2E_PAGE_BYTES;
    clut_bytes = P2E_CLUT_BYTES(blocks);
    resident_scene = scene;
    printf("P2E textures scene=%u count=%u tex_bytes=%u clut_bytes=%u\n", (unsigned)scene, textures,
           texture_bytes, clut_bytes);
#if P2E_FEATURE_SECTORS
    slot_page = TEX_PAGE + pages + P2E_CLUT_BYTES(blocks) / P2E_PAGE_BYTES;
    slot_pages = each;
    if (header->sector_slots) {
        printf("P2E texture slots scene=%u slots=%u slot_bytes=%u\n", (unsigned)scene,
               (unsigned)header->sector_slots, each * P2E_PAGE_BYTES);
        texture_bytes += header->sector_slots * each * P2E_PAGE_BYTES; // reserved
    }
#endif
    return NULL;
}

#if P2E_FEATURE_SECTORS
static int in_group(const P2ePak *data, unsigned i, uint32_t offset, uint32_t size)
{
    return data->entries[i].type == P2E_ASSET_TEXTURE && data->entries[i].offset >= offset &&
           data->entries[i].offset - offset < size;
}

// The slot's own pages: the sector's textures, then its palettes, packed as the
// scene's are.
const char *renderer_sector_upload(const P2ePak *data, const P2eSector *record, unsigned slot)
{
    unsigned page = slot_page + slot * slot_pages, large_blocks = 0;
    for (unsigned i = 0; i < data->header->asset_count; ++i) {
        if (!in_group(data, i, record->group_offset, record->group_size)) continue;
        const P2eTextureHeader *t = p2e_pak_blob(data, i);
        if (t && t->psm == P2E_PSMT8) large_blocks += P2E_CLUT_BLOCKS(t->psm);
    }
    unsigned large = (page + record->texture_pages) * 32, small = large + large_blocks;
    for (unsigned i = 0; i < data->header->asset_count && !error; ++i) {
        if (!in_group(data, i, record->group_offset, record->group_size)) continue;
        const P2eTextureHeader *t = p2e_pak_blob(data, i);
        if (!t) return "A texture of the sector is not loaded";
        unsigned clut = 0;
        if (t->psm != P2E_PSMCT32) {
            unsigned *cursor = t->psm == P2E_PSMT8 ? &large : &small;
            clut = *cursor;
            *cursor += P2E_CLUT_BLOCKS(t->psm);
        }
        upload(i, t, page, clut);
        if (!error) crash.asset = i;
        page += P2E_TEXTURE_PAGES(t->psm, t->width, t->height);
    }
    bound_texture = P2E_NONE;
    if (record->texture_pages) {
        if (reserve(1)) reg(GS_REG_TEXFLUSH, 0);
        finish();
    }
    return error;
}

void renderer_sector_release(const P2ePak *data, uint32_t offset, uint32_t size)
{
    for (unsigned i = 0; i < data->header->asset_count; ++i)
        if (in_group(data, i, offset, size)) tex0[i] = 0;
    bound_texture = P2E_NONE;
    mesh_forget();
}
#endif

const char *renderer_init(void)
{
    if (dma_channel_initialize(DMA_CHANNEL_GIF, NULL, 0) < 0 ||
        graph_initialize(0, WIDTH, HEIGHT, GS_PSM_32, 0, 0) < 0)
        return "Video initialization failed";
    if (graph_get_region() == GRAPH_MODE_PAL)
        graph_set_screen(0, 32, WIDTH, HEIGHT);
    back = 1;
#if P2E_FEATURE_3D
    targets = (MeshTargets){GS_SET_ZBUF(Z_PAGE, GS_ZBUF_16S, 0), tex0};
#endif
    if (reserve(1)) reg(GS_REG_TEXFLUSH, 0);
    finish();
#if P2E_FEATURE_3D
    if (!error) return vu_init();
#endif
    return error;
}

static void clear(const uint8_t *color)
{
    bound_texture = P2E_NONE;
    overlay_prim = 0;
    if (!reserve(20)) return;
    reg(GS_REG_FRAME, GS_SET_FRAME(back * COLOR_PAGES, WIDTH / 64, GS_PSM_32, 0));
    reg(GS_REG_ZBUF, GS_SET_ZBUF(Z_PAGE, GS_ZBUF_16S, 0));
    reg(GS_REG_XYOFFSET, GS_SET_XYOFFSET(ORIGIN_X, ORIGIN_Y));
    reg(GS_REG_SCISSOR, GS_SET_SCISSOR(0, WIDTH - 1, 0, HEIGHT - 1));
    reg(GS_REG_PRMODECONT, 1);
    reg(GS_REG_DTHE, 0);
    reg(GS_REG_PABE, 0);
    reg(GS_REG_FBA, 0);
    reg(GS_REG_SCANMSK, 0);
    reg(GS_REG_COLCLAMP, 1);
    reg(GS_REG_TEST, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    reg(GS_REG_PRIM, GIF_PRIM_SPRITE);
    reg(GS_REG_RGBAQ, GS_SET_RGBAQ(color[0], color[1], color[2], 128, 0x3f800000));
    reg(GS_REG_XYZ2, GS_SET_XYZ(ORIGIN_X, ORIGIN_Y, 0));
    reg(GS_REG_XYZ2, GS_SET_XYZ(ORIGIN_X + WIDTH * 16, ORIGIN_Y + HEIGHT * 16, 0));
    reg(GS_REG_TEX1, GS_SET_TEX1(1, 0, 1, 1, 0, 0, 0));
    reg(GS_REG_CLAMP, 0);
    reg(GS_REG_ALPHA, GS_SET_ALPHA(0, 1, 0, 1, 0));
}

static unsigned unity(unsigned c)
{
    return (c * 128 + 127) / 255;
}

enum { ROTATED, QUADS };

static u32 material(uint32_t texture, const uint8_t *color, int kind)
{
    int textured = texture != P2E_NONE;
    // Meshes precede all 2D calls. Enter always-pass, masked depth only once,
    // and undo what an additive mesh left in the blend equation.
    if (!overlay_prim) {
        reg(GS_REG_TEST, GS_SET_TEST(1, 6, 0, 0, 0, 0, 1, 1));
        reg(GS_REG_ZBUF, GS_SET_ZBUF(Z_PAGE, GS_ZBUF_16S, 1));
        reg(GS_REG_ALPHA, GS_SET_ALPHA(0, 1, 0, 1, 0));
    }
    if (textured && texture != bound_texture) {
        reg(GS_REG_TEX0, tex0[texture]);
        bound_texture = texture;
        ++stats->tex_binds;
    }
    unsigned type = kind == QUADS ? GIF_PRIM_SPRITE : GIF_PRIM_TRIANGLE;
    unsigned prim = GS_SET_PRIM(type, 0, textured, 0, 1, 0, 0, 0, 0);
    if (prim != overlay_prim) reg(GS_REG_PRIM, prim);
    unsigned r = color[0], g = color[1], b = color[2];
    if (textured) {
        r = unity(r);
        g = unity(g);
        b = unity(b);
    }
    u32 tint = r | (g << 8) | (b << 16) | (unity(color[3]) << 24);
    if (kind == QUADS && (prim != overlay_prim || tint != quad_tint)) {
        reg(GS_REG_RGBAQ, tint | ((u64)0x3f800000 << 32)); // Q = 1
        quad_tint = tint;
    }
    overlay_prim = prim;
    return tint;
}

static u32 bits(float f)
{
    u32 result;
    memcpy(&result, &f, sizeof result);
    return result;
}

static float clamp_ndc(float a)
{
    return a < -1 ? -1 : a > 1 ? 1 : a;
}

static void emit(const Vertex *p, u32 color)
{
    float q = 1.0f / p->w;
    // GL samples at half-integer pixel centers. GS samples at integer centers.
    unsigned x = ORIGIN_X - 8 + (unsigned)((1 + clamp_ndc(p->x * q)) * (WIDTH * 8) + 0.5f);
    unsigned y = ORIGIN_Y - 8 + (unsigned)((1 - clamp_ndc(p->y * q)) * (HEIGHT * 8) + 0.5f);
    unsigned z = (unsigned)((1 - clamp_ndc(p->z * q)) * 32767.5f + 0.5f);
    reg(GS_REG_ST, GS_SET_ST(bits(p->u * q), bits(p->v * q)));
    reg(GS_REG_RGBAQ, color | ((u64)bits(q) << 32));
    reg(GS_REG_XYZ2, GS_SET_XYZ(x, y, z));
}

static float distance_to_plane(const Vertex *p, int plane)
{
    float a = plane < 2 ? p->z : plane < 4 ? p->x : p->y;
    return (plane & 1) ? p->w - a : p->w + a;
}

static Vertex intersect(Vertex a, Vertex b, float t)
{
    return (Vertex){
        a.x + t * (b.x - a.x), a.y + t * (b.y - a.y),
        a.z + t * (b.z - a.z), a.w + t * (b.w - a.w),
        a.u + t * (b.u - a.u), a.v + t * (b.v - a.v)
    };
}

// Sutherland-Hodgman for a rotated quad against the four XY planes. Clip the
// outline once, without a shared diagonal.
static void polygon(const Vertex *vertices, u32 color)
{
    enum { CAP = 9 };
    int n = 4;
    Vertex scratch[2][CAP];
    Vertex *in = scratch[0], *out = scratch[1];
    memcpy(in, vertices, n * sizeof *in);
    int clipped = 0;
    for (int plane = 2; plane < 6; ++plane) {
        int m = 0;
        Vertex prev = in[n - 1];
        float d0 = distance_to_plane(&prev, plane);
        for (int i = 0; i < n; ++i) {
            Vertex cur = in[i];
            float d1 = distance_to_plane(&cur, plane);
            if ((d0 < 0 && d1 > 0) || (d0 > 0 && d1 < 0)) {
                if (m == CAP) { error = "Clip buffer overflow"; return; }
                out[m++] = intersect(prev, cur, d0 / (d0 - d1));
            }
            if (d1 >= 0) {
                if (m == CAP) { error = "Clip buffer overflow"; return; }
                out[m++] = cur;
            } else clipped = 1;
            prev = cur;
            d0 = d1;
        }
        if (m < 3) return;
        n = m;
        Vertex *swap = in;
        in = out;
        out = swap;
    }
    if (clipped) ++stats->clipped;
    for (int i = 0; i < n; ++i)
        if (in[i].w <= 0) return;
    for (int i = 2; i < n; ++i) {
        if (!reserve(9)) return;
        emit(&in[0], color);
        emit(&in[i - 1], color);
        emit(&in[i], color);
        ++stats->triangles;
    }
}

#if P2E_FEATURE_3D
static void set_view(void *ctx, const P2eView *view)
{
    (void)ctx;
    mesh_view(view);
}

static void mesh(void *ctx, const P2eMeshDraw *draw)
{
    (void)ctx;
    if (error) return;
    if (!in_3d) flush(); // PATH3 must be idle before the chain starts
    if (error) return;
    in_3d = 1;
    mesh_draw(&targets, draw);
}

// Waits for VU1 before 2D items, or the end of the frame, use the GIF again.
static void end_3d(void)
{
    if (!in_3d) return;
    in_3d = 0;
    const char *failure = mesh_end(&meshes);
    if (failure) error = failure;
    bound_texture = P2E_NONE;
    overlay_prim = 0;
}
#else
// Common code can set a camera even when there is nothing to draw.
static void set_view(void *ctx, const P2eView *view) { (void)ctx; (void)view; }
static void mesh(void *ctx, const P2eMeshDraw *draw)
{
    (void)ctx;
    (void)draw;
    error = "GAME.PAK requires 3D rendering";
}
static void end_3d(void) {}
#endif

// Same half-pixel origin as emit(). Adjacent edges round identically.
static u64 corner(float x, float y)
{
    unsigned sx = ORIGIN_X - 8 + (unsigned)(x * 16 + 0.5f);
    unsigned sy = ORIGIN_Y - 8 + (unsigned)(y * 16 + 0.5f);
    return GS_SET_XYZ(sx, sy, 0);
}

// Common code clips the quad and insets atlas UVs. With Q=1, floating ST
// preserves repeat, mirrored U and fractional endpoints without UV overflow.
static void quads(void *ctx, uint32_t texture, const P2eQuad *q, uint32_t n,
                  const uint8_t color[4])
{
    (void)ctx;
    end_3d();
    if (!n || n > P2E_MAX_QUADS_PER_DRAW) { error = "Invalid quad batch"; return; }
    int textured = texture != P2E_NONE;
    // Six state writes at most, then a tag and one or two QWs per sprite.
    if (!reserve(8 + n * (textured ? 2 : 1))) return;
    material(texture, color, QUADS);
    end_ad();
    qword_t *tag = packet + count++;
    tag->dw[0] = GIF_SET_TAG(2 * n, 1, 0, 0, GIF_FLG_REGLIST, textured ? 2 : 1);
    tag->dw[1] = textured ? GIF_REG_ST | (GIF_REG_XYZ2 << 4) : GIF_REG_XYZ2;
    if (textured) {
        for (unsigned i = 0; i < n; ++i, ++q) {
            packet[count].dw[0] = GS_SET_ST(bits(q->u0), bits(q->v0));
            packet[count++].dw[1] = corner(q->x0, q->y0);
            packet[count].dw[0] = GS_SET_ST(bits(q->u1), bits(q->v1));
            packet[count++].dw[1] = corner(q->x1, q->y1);
        }
    } else {
        for (unsigned i = 0; i < n; ++i, ++q) {
            packet[count].dw[0] = corner(q->x0, q->y0);
            packet[count++].dw[1] = corner(q->x1, q->y1);
        }
    }
    stats->sprites += n;
    ++stats->batches;
}

static void sprite(void *ctx, const P2eSpriteDraw *s)
{
    (void)ctx;
    end_3d();
    if (!reserve(8)) return;
    u32 tint = material(s->texture, s->color, ROTATED);
    float c = cosf(s->rotation), n = sinf(s->rotation);
    Vertex v[4];
    for (int i = 0; i < 4; ++i) {
        int right = i == 1 || i == 2, bottom = i >= 2;
        float x = (right - 0.5f) * s->size[0], y = (bottom - 0.5f) * s->size[1];
        v[i] = (Vertex){
            (s->center[0] + c*x - n*y) * (2.0f / WIDTH) - 1,
            1 - (s->center[1] + n*x + c*y) * (2.0f / HEIGHT),
            0, 1, s->uv[2*right], s->uv[2*bottom + 1]
        };
    }
    polygon(v, tint);
    ++stats->sprites;
}

#if P2E_FEATURE_3D
// Adds the 3D pass to the frame counters and reports it once a second.
static void account_3d(uint32_t hidden)
{
#if P2E_PROFILE
    stats->culled = hidden + meshes.culled;
    stats->submitted_batches = stats->batches + meshes.inside + meshes.clipping;
    stats->chain_qw = meshes.chain.qw;
    stats->vif_ticks = meshes.chain.wait_ticks;
#endif
#ifdef P2E_EE_ONLY
    static const char path[] = "ee";
#else
    static const char path[] = "vu1";
#if P2E_PROFILE
    // Reject ambiguous 16-bit VU counts. Clipping can add up to six triangles
    // per input, and a clipped input is counted only once.
    stats->uncertain_counts = meshes.input_triangles >= meshes.clipped + 65536 ||
        meshes.input_triangles + 6 * meshes.clipped >= meshes.triangles + 65536;
#endif
    stats->vu_batches = meshes.inside + meshes.clipping;
    stats->gif_qw += meshes.triangles * 9; // XGKICK
#endif
    stats->triangles += meshes.triangles;
    stats->clipped += meshes.clipped;
    stats->tex_binds += meshes.tex_binds;
    stats->gif_qw += meshes.direct_qw;
    stats->finish_ticks += meshes.chain.wait_ticks;
    static int due;
    if (frames++ % 60 == 0) due = meshes.meshes != 0 || meshes.batches != 0;
    if (!due || sectors_reading()) return; // a line would wait for the read
    due = 0;
    printf("P2E render frame=%u path=%s meshes=%u hidden=%u batches=%u culled=%u inside=%u "
           "clip=%u tris_in=%u tris_out=%u tris_clipped=%u chain_qw=%u kicks=%u "
           "ee_us=%u wait_us=%u\n",
           frames - 1, path, meshes.meshes, (unsigned)hidden, meshes.batches, meshes.culled,
           meshes.inside, meshes.clipping, meshes.input_triangles, meshes.triangles,
           meshes.clipped, meshes.chain.qw, meshes.chain.kicks,
           (unsigned)(meshes.build_ticks * 1000000 / kBUSCLK),
           (unsigned)(meshes.chain.wait_ticks * 1000000 / kBUSCLK));
}
#endif

static unsigned warning_frames, warning_kind;

void renderer_warning(unsigned kind)
{
    warning_kind = kind;
    warning_frames = 180;
}

// The game need not contain a font. Draw the message with solid GS sprites.
static void notice_box(unsigned x, unsigned y, unsigned w, unsigned h)
{
    reg(GS_REG_XYZ2, GS_SET_XYZ(ORIGIN_X + x*16, ORIGIN_Y + y*16, 0));
    reg(GS_REG_XYZ2, GS_SET_XYZ(ORIGIN_X + (x+w)*16, ORIGIN_Y + (y+h)*16, 0));
}

static void draw_notice(const char *message, int ok)
{
    static const unsigned char glyphs[26][5] = {
        ['A'-'A'] = {2,5,7,5,5}, ['D'-'A'] = {6,5,5,5,6}, ['E'-'A'] = {7,4,6,4,7},
        ['F'-'A'] = {7,4,6,4,4}, ['I'-'A'] = {7,2,2,2,7}, ['L'-'A'] = {4,4,4,4,7},
        ['P'-'A'] = {6,5,6,4,4}, ['R'-'A'] = {6,5,6,5,5}, ['S'-'A'] = {7,4,7,1,7},
        ['V'-'A'] = {5,5,5,5,2}, ['N'-'A'] = {5,7,7,7,5}, ['O'-'A'] = {2,5,5,5,2},
        ['U'-'A'] = {5,5,5,5,7}
    };
    unsigned width = strlen(message) * 16;
    if (!reserve(8 + (width / 16) * 15 * 2)) return;
    reg(GS_REG_TEST, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    reg(GS_REG_ZBUF, GS_SET_ZBUF(Z_PAGE, GS_ZBUF_16S, 1));
    reg(GS_REG_PRIM, GIF_PRIM_SPRITE);
    reg(GS_REG_RGBAQ, GS_SET_RGBAQ(16, 16, 24, 128, 0x3f800000));
    notice_box(306 - width / 2, 36, width + 28, 36);
    reg(GS_REG_RGBAQ, ok ? GS_SET_RGBAQ(96, 255, 160, 128, 0x3f800000)
                                 : GS_SET_RGBAQ(255, 112, 96, 128, 0x3f800000));
    for (unsigned i = 0; message[i]; ++i) {
        if (message[i] == ' ') continue;
        for (unsigned y = 0; y < 5; ++y)
            for (unsigned x = 0; x < 3; ++x)
                if (glyphs[message[i] - 'A'][y] & (4u >> x))
                    notice_box(322 - width / 2 + i*16 + x*4, 44 + y*4, 4, 4);
    }
}

#if P2E_FEATURE_NETWORK
// The network's messages: the game need not contain a font, and unlike the
// notices above they name addresses and file settings.
enum { MESSAGE_LINES = 3, MESSAGE_CHARS = 50, ADVANCE = 12, LINE_HEIGHT = 22, MESSAGE_Y = 298 /* below the middle of the screen */ };
static char message_text[MESSAGE_LINES][MESSAGE_CHARS + 1];
static unsigned message_lines;

void renderer_message(const char *lines, unsigned stride, unsigned count)
{
    message_lines = count < MESSAGE_LINES ? count : MESSAGE_LINES;
    for (unsigned i = 0; i < message_lines; ++i) snprintf(message_text[i], sizeof message_text[i], "%s", lines + i * stride);
}

// Five by seven cells, a row a byte, the left column in bit 4. NULL: a space.
static const unsigned char *glyph(char c)
{
    static const char known[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:=-/()'";
    static const unsigned char cells[sizeof known - 1][7] = {
        {14, 17, 17, 31, 17, 17, 17}, // A
        {30, 17, 17, 30, 17, 17, 30}, // B
        {14, 17, 16, 16, 16, 17, 14}, // C
        {30, 17, 17, 17, 17, 17, 30}, // D
        {31, 16, 16, 30, 16, 16, 31}, // E
        {31, 16, 16, 30, 16, 16, 16}, // F
        {14, 17, 16, 23, 17, 17, 14}, // G
        {17, 17, 17, 31, 17, 17, 17}, // H
        {14,  4,  4,  4,  4,  4, 14}, // I
        { 7,  2,  2,  2,  2, 18, 12}, // J
        {17, 18, 20, 24, 20, 18, 17}, // K
        {16, 16, 16, 16, 16, 16, 31}, // L
        {17, 27, 21, 21, 17, 17, 17}, // M
        {17, 17, 25, 21, 19, 17, 17}, // N
        {14, 17, 17, 17, 17, 17, 14}, // O
        {30, 17, 17, 30, 16, 16, 16}, // P
        {14, 17, 17, 17, 21, 18, 13}, // Q
        {30, 17, 17, 30, 20, 18, 17}, // R
        {15, 16, 16, 14,  1,  1, 30}, // S
        {31,  4,  4,  4,  4,  4,  4}, // T
        {17, 17, 17, 17, 17, 17, 14}, // U
        {17, 17, 17, 17, 17, 10,  4}, // V
        {17, 17, 17, 21, 21, 21, 10}, // W
        {17, 17, 10,  4, 10, 17, 17}, // X
        {17, 17, 10,  4,  4,  4,  4}, // Y
        {31,  1,  2,  4,  8, 16, 31}, // Z
        {14, 17, 19, 21, 25, 17, 14}, // 0
        { 4, 12,  4,  4,  4,  4, 14}, // 1
        {14, 17,  1,  2,  4,  8, 31}, // 2
        {31,  2,  4,  2,  1, 17, 14}, // 3
        { 2,  6, 10, 18, 31,  2,  2}, // 4
        {31, 16, 30,  1,  1, 17, 14}, // 5
        { 6,  8, 16, 30, 17, 17, 14}, // 6
        {31,  1,  2,  4,  8,  8,  8}, // 7
        {14, 17, 17, 14, 17, 17, 14}, // 8
        {14, 17, 17, 15,  1,  2, 12}, // 9
        { 0,  0,  0,  0,  0, 12, 12}, // .
        { 0,  0,  0,  0, 12,  4,  8}, // ,
        { 0, 12, 12,  0, 12, 12,  0}, // :
        { 0,  0, 31,  0, 31,  0,  0}, // =
        { 0,  0,  0, 31,  0,  0,  0}, // -
        { 0,  1,  2,  4,  8, 16,  0}, // /
        { 2,  4,  8,  8,  8,  4,  2}, // (
        { 8,  4,  2,  2,  2,  4,  8}, // )
        {12,  4,  8,  0,  0,  0,  0}, // '
    };
    const char *at = strchr(known, c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
    return c && at ? cells[at - known] : NULL;
}

static void draw_message(void)
{
    if (!message_lines || !reserve(8)) return;
    unsigned widest = 0;
    for (unsigned i = 0; i < message_lines; ++i)
        if (strlen(message_text[i]) > widest) widest = strlen(message_text[i]);
    const unsigned width = widest * ADVANCE, height = message_lines * LINE_HEIGHT;
    reg(GS_REG_TEST, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    reg(GS_REG_ZBUF, GS_SET_ZBUF(Z_PAGE, GS_ZBUF_16S, 1));
    reg(GS_REG_PRIM, GIF_PRIM_SPRITE);
    reg(GS_REG_RGBAQ, GS_SET_RGBAQ(16, 16, 24, 128, 0x3f800000));
    notice_box(WIDTH / 2 - width / 2 - 12, MESSAGE_Y - 12, width + 24, height + 14);
    for (unsigned i = 0; i < message_lines; ++i) {
        const unsigned x0 = WIDTH / 2 - strlen(message_text[i]) * ADVANCE / 2, y0 = MESSAGE_Y + i * LINE_HEIGHT;
        for (unsigned k = 0; message_text[i][k]; ++k) {
            const unsigned char *rows = glyph(message_text[i][k]);
            if (!rows || !reserve(2 * 35 + 1)) continue;
            reg(GS_REG_RGBAQ, GS_SET_RGBAQ(232, 232, 240, 128, 0x3f800000));
            for (unsigned y = 0; y < 7; ++y)
                for (unsigned x = 0; x < 5; ++x)
                    if (rows[y] & (16u >> x)) notice_box(x0 + k * ADVANCE + x * 2, y0 + y * 2, 2, 2);
        }
    }
}
#endif

#if P2E_FEATURE_PARTICLES
// Canvas particles: one sprite each with its own colour, over the frame as
// every 2D item is. Additive ones change the blend equation and put it back.
static void canvas_particles(const P2eParticleDraw *p)
{
    end_3d();
    if (error) return;
    const int textured = p->texture != P2E_NONE, additive = (p->flags & P2E_MAT_ADDITIVE) != 0;
    const unsigned registers = textured ? 5 : 3, words = p->count * registers;
    // The material, the blend equation, a tag and the data.
    if (!reserve(16 + (words + 1) / 2)) return;
    static const uint8_t white[4] = {255, 255, 255, 255};
    material(p->texture, white, QUADS);
    if (additive) reg(GS_REG_ALPHA, GS_SET_ALPHA(0, 2, 0, 1, 0));
    end_ad();
    qword_t *tag = packet + count++;
    tag->dw[0] = GIF_SET_TAG(p->count, 1, 0, 0, GIF_FLG_REGLIST, registers);
    tag->dw[1] = textured ? GIF_REG_RGBAQ | (GIF_REG_ST << 4) | (GIF_REG_XYZ2 << 8) |
                                (GIF_REG_ST << 12) | (GIF_REG_XYZ2 << 16)
                          : GIF_REG_RGBAQ | (GIF_REG_XYZ2 << 4) | (GIF_REG_XYZ2 << 8);
    u64 *out = (u64 *)(packet + count);
    for (unsigned i = 0; i < p->count; ++i) {
        const float *a = p->positions + 8 * i, *b = a + 4;
        const uint8_t *c = p->colors + 8 * i;
        unsigned r = c[0], g = c[1], bl = c[2];
        if (textured) r = unity(r), g = unity(g), bl = unity(bl);
        quad_tint = r | (g << 8) | (bl << 16) | (unity(c[3]) << 24);
        *out++ = quad_tint | ((u64)0x3f800000 << 32);
        if (textured) *out++ = GS_SET_ST(bits(a[2]), bits(a[3]));
        *out++ = corner(a[0], a[1]);
        if (textured) *out++ = GS_SET_ST(bits(b[2]), bits(b[3]));
        *out++ = corner(b[0], b[1]);
    }
    if (words & 1) *out = 0;
    count += (words + 1) / 2;
    if (additive) reg(GS_REG_ALPHA, GS_SET_ALPHA(0, 1, 0, 1, 0));
    stats->sprites += p->count;
    ++stats->batches;
}

static void particles(void *ctx, const P2eParticleDraw *p)
{
    (void)ctx;
    if (error) return;
    if (p->canvas) {
        canvas_particles(p);
        return;
    }
#if P2E_FEATURE_3D
    if (!in_3d) flush(); // PATH3 must be idle before the chain starts
    if (error) return;
    in_3d = 1;
    mesh_particles(&targets, p);
#else
    error = "GAME.PAK requires 3D rendering";
#endif
}
#else
#define particles NULL
#endif

#if P2E_FEATURE_SKINNING
static float *skin_streams(void *ctx, uint32_t vertices)
{
    (void)ctx;
    return mesh_skin_streams(vertices);
}
#else
#define skin_streams NULL
#endif

const char *renderer_frame(const P2eWorld *world, RenderStats *out)
{
    const P2eRenderer renderer = {NULL, set_view, mesh, quads, sprite, skin_streams, particles};
    stats = out;
    *stats = (RenderStats){ .textures_bytes = texture_bytes };
#if P2E_PROFILE
    stats->clut_bytes = clut_bytes;
    // The set of the first scene is start-up work, not a frame's.
    if (frames_started++) stats->upload_bytes = pending_upload;
    pending_upload = 0;
#endif
#if P2E_FEATURE_3D
    meshes = (MeshStats){0};
#endif
    clear(world->scene->clear_color);
    uint32_t hidden = p2e_world_draw(world, &renderer);
    end_3d();
    if (warning_frames) {
        --warning_frames;
        draw_notice(warning_kind == WARNING_SILENT ? "NO AUDIO" :
                    warning_kind == WARNING_SAVE ? "SAVE FAILED" : "LOAD FAILED", 0);
    }
#if P2E_PROFILE
    else {
        int notice = profile_notice();
        if (notice) draw_notice(notice > 0 ? "PERF SAVED" : "PERF FAILED", notice > 0);
    }
#endif
#if P2E_FEATURE_NETWORK
    draw_message();
#endif
    finish();
    if (error) return error;
#if P2E_FEATURE_3D
    account_3d(hidden);
#else
    (void)hidden;
#if P2E_PROFILE
    stats->submitted_batches = stats->batches;
#endif
#endif
    u64 start = GetTimerSystemTime();
    *GS_REG_CSR = 8;
    if (!wait_event(8)) return "GS vertical sync timeout";
    stats->vsync_ticks = GetTimerSystemTime() - start;
    graph_set_framebuffer_filtered(back * COLOR_PAGES * 2048, WIDTH, GS_PSM_32, 0, 0);
    back ^= 1;
    stats = NULL;
    return NULL;
}
