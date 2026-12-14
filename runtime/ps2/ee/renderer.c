#include "renderer.h"
#include "vu.h"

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
    PACKET_QW = 4096, OFFSET = 2048 * 16,
    COLOR_PAGES = WIDTH / 64 * (HEIGHT / 32),
    Z_PAGE = 2 * COLOR_PAGES, TEX_PAGE = Z_PAGE + WIDTH / 64 * (HEIGHT / 64)
};

typedef struct {
    float x, y, z, w, u, v;
} Vertex;

static qword_t packet[PACKET_QW] __attribute__((aligned(64)));
static unsigned count, ad_count;
static u64 tex0[P2E_MAX_ASSETS];
static unsigned texture_bytes, back;
static const char *error;
static const P2ePak *pak;
static P2eMat4 vp;
static RenderStats *stats;
static uint32_t bound_texture, overlay_prim, quad_tint;

static void send_packet(unsigned size)
{
    if (stats) stats->gif_qw += size;
    if (dma_channel_send_normal(DMA_CHANNEL_GIF, packet, size, 0, 0) < 0 ||
        dma_channel_wait(DMA_CHANNEL_GIF, TIMEOUT) < 0)
        error = "GIF DMA timeout";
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
    if (stats) stats->finish_ticks += GetTimerSystemTime() - start;
}

static unsigned exponent(unsigned dimension)
{
    unsigned n = 0;
    while ((1u << n) < dimension) ++n;
    return n;
}

static void upload(unsigned index, const P2eTextureHeader *t, unsigned *page)
{
    // Reserve whole CT32 pages, including TBW padding on narrow textures.
    unsigned stride = (t->width + 63) / 64;
    unsigned pages = stride * ((t->height + 31) / 32);
    if (pages > 512 - *page) {
        error = "Textures exceed GS memory";
        return;
    }
    unsigned block = *page * 32;
    *page += pages;
    tex0[index] = GS_SET_TEX0_SMALL(block, stride, GS_PSM_32, exponent(t->width),
                                    exponent(t->height), 1, 0);
    if (!reserve(4)) return;
    reg(GS_REG_BITBLTBUF, GS_SET_BITBLTBUF(0, 0, 0, block, stride, GS_PSM_32));
    reg(GS_REG_TRXPOS, 0);
    reg(GS_REG_TRXREG, GS_SET_TRXREG(t->width, t->height));
    reg(GS_REG_TRXDIR, 0);
    flush();

    const uint8_t *src = (const uint8_t *)t + t->pixel_offset;
    unsigned left = t->pixel_size;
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

const char *renderer_init(const P2ePak *data)
{
    pak = data;
    if (dma_channel_initialize(DMA_CHANNEL_GIF, NULL, 0) < 0 ||
        graph_initialize(0, WIDTH, HEIGHT, GS_PSM_32, 0, 0) < 0)
        return "Video initialization failed";
    if (graph_get_region() == GRAPH_MODE_PAL)
        graph_set_screen(0, 32, WIDTH, HEIGHT);
    back = 1;
    unsigned page = TEX_PAGE;
    for (unsigned i = 0; i < data->header->asset_count && !error; ++i)
        if (data->entries[i].type == P2E_ASSET_TEXTURE)
            upload(i, p2e_pak_blob(data, i), &page);
    texture_bytes = (page - TEX_PAGE) * 8192;
    if (reserve(1)) reg(GS_REG_TEXFLUSH, 0);
    finish();
    return error ? error : vu_init(pak);
}

static void clear(const uint8_t *color)
{
    bound_texture = P2E_NONE;
    overlay_prim = 0;
    if (!reserve(20)) return;
    reg(GS_REG_FRAME, GS_SET_FRAME(back * COLOR_PAGES, WIDTH / 64, GS_PSM_32, 0));
    reg(GS_REG_ZBUF, GS_SET_ZBUF(Z_PAGE, GS_ZBUF_16S, 0));
    reg(GS_REG_XYOFFSET, GS_SET_XYOFFSET(OFFSET, OFFSET));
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
    reg(GS_REG_XYZ2, GS_SET_XYZ(OFFSET, OFFSET, 0));
    reg(GS_REG_XYZ2, GS_SET_XYZ(OFFSET + WIDTH * 16, OFFSET + HEIGHT * 16, 0));
    reg(GS_REG_TEX1, GS_SET_TEX1(1, 0, 1, 1, 0, 0, 0));
    reg(GS_REG_CLAMP, 0);
    reg(GS_REG_ALPHA, GS_SET_ALPHA(0, 1, 0, 1, 0));
}

static unsigned unity(unsigned c)
{
    return (c * 128 + 127) / 255;
}

enum { MESH, ROTATED, QUADS };

static u32 material(uint32_t texture, const uint8_t *color, int kind)
{
    int textured = texture != P2E_NONE;
    // Meshes precede all 2D calls. Enter always-pass, masked depth only once.
    if (!overlay_prim) {
        reg(GS_REG_TEST, GS_SET_TEST(1, 6, 0, 0, 0, 0, 1, kind == MESH ? 3 : 1));
        reg(GS_REG_ZBUF, GS_SET_ZBUF(Z_PAGE, GS_ZBUF_16S, kind != MESH));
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
    if (kind != MESH) overlay_prim = prim;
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
    unsigned x = OFFSET - 8 + (unsigned)((1 + clamp_ndc(p->x * q)) * (WIDTH * 8) + 0.5f);
    unsigned y = OFFSET - 8 + (unsigned)((1 - clamp_ndc(p->y * q)) * (HEIGHT * 8) + 0.5f);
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

// Homogeneous Sutherland-Hodgman, including the near plane before division.
// A mesh triangle gains at most six vertices. A rotated quad only needs
// the four XY planes. Clip the outline once, without a shared diagonal.
static void polygon(const Vertex *vertices, int n, u32 color)
{
    enum { CAP = 9 };
    Vertex scratch[2][CAP];
    Vertex *in = scratch[0], *out = scratch[1];
    memcpy(in, vertices, n * sizeof *in);
    int clipped = 0;
    for (int plane = n == 4 ? 2 : 0; plane < 6; ++plane) {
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

static void set_view(void *ctx, const P2eView *view)
{
    (void)ctx;
    const float fov = view->fov_y, near_z = view->near_z, far_z = view->far_z;
    P2eMat4 p = {0};
    p.m[5] = 1.0f / tanf(fov * 0.5f);
    p.m[0] = p.m[5] * 0.75f;
    p.m[10] = (far_z + near_z) / (near_z - far_z);
    p.m[11] = -1;
    p.m[14] = 2 * near_z * far_z / (near_z - far_z);
    p2e_mat4_mul(&vp, &p, &view->view);
}

// Material flags, vertex colours, lighting and fog are not implemented yet.
static void mesh(void *ctx, const P2eMeshDraw *draw)
{
    (void)ctx;
    const uint32_t index = draw->mesh, texture = draw->texture;
    const P2eMat4 *world = draw->world;
    const uint8_t *color = draw->color;
    const P2eMeshHeader *h = p2e_pak_blob(pak, index);
    const uint8_t *base = (const uint8_t *)h;
    const float *pos = (const float *)(base + h->position_offset);
    const float *uv = (const float *)(base + h->uv_offset);
    if (!reserve(4)) return;
    u32 tint = material(texture, color, MESH);
    P2eMat4 mvp;
    p2e_mat4_mul(&mvp, &vp, world);
    if (vu_inside(index, &mvp)) {
        finish(); // PATH3 state and previous primitives must precede XGKICK.
        for (unsigned i = 0; i < h->vertex_count && !error; ) {
            unsigned n = h->vertex_count - i;
            if (n > h->batch_vertex_count) n = h->batch_vertex_count;
            error = vu_batch(&mvp, pos + 4*i, uv + 4*i, n, tint);
            if (error) return;
            stats->triangles += n / 3;
            ++stats->vu_batches;
            i += n;
        }
        return;
    }
    const float *m = mvp.m;
    for (unsigned i = 0; i < h->vertex_count && !error; i += 3) {
        Vertex v[3];
        for (int j = 0; j < 3; ++j, pos += 4, uv += 4) {
            float p[4];
            for (int k = 0; k < 4; ++k)
                p[k] = m[k] * pos[0] + m[4+k] * pos[1] + m[8+k] * pos[2] + m[12+k];
            v[j] = (Vertex){p[0], p[1], p[2], p[3], uv[0], uv[1]};
        }
        polygon(v, 3, tint);
    }
}

// Same half-pixel origin as emit(). Adjacent edges round identically.
static u64 corner(float x, float y)
{
    unsigned sx = OFFSET - 8 + (unsigned)(x * 16 + 0.5f);
    unsigned sy = OFFSET - 8 + (unsigned)(y * 16 + 0.5f);
    return GS_SET_XYZ(sx, sy, 0);
}

// Common code clips the quad and insets atlas UVs. With Q=1, floating ST
// preserves repeat, mirrored U and fractional endpoints without UV overflow.
static void quads(void *ctx, uint32_t texture, const P2eQuad *q, uint32_t n,
                  const uint8_t color[4])
{
    (void)ctx;
    if (!n || n > P2E_MAX_QUADS_PER_DRAW) { error = "Invalid quad batch"; return; }
    int textured = texture != P2E_NONE;
    // Five state writes at most, then a tag and one or two QWs per sprite.
    if (!reserve(6 + n * (textured ? 2 : 1))) return;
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
    if (!reserve(4)) return;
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
    polygon(v, 4, tint);
    ++stats->sprites;
}

const char *renderer_frame(const P2eWorld *world, RenderStats *out)
{
    const P2eRenderer renderer = {NULL, set_view, mesh, quads, sprite};
    stats = out;
    *stats = (RenderStats){ .textures_bytes = texture_bytes };
    clear(world->scene->clear_color);
    p2e_world_draw(world, &renderer);
    finish();
    if (error) return error;
    u64 start = GetTimerSystemTime();
    *GS_REG_CSR = 8;
    if (!wait_event(8)) return "GS vertical sync timeout";
    stats->vsync_ticks = GetTimerSystemTime() - start;
    graph_set_framebuffer_filtered(back * COLOR_PAGES * 2048, WIDTH, GS_PSM_32, 0, 0);
    back ^= 1;
    stats = NULL;
    return NULL;
}
