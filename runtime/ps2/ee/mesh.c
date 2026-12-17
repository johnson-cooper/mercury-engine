#include "p2e_features.h"
#if P2E_FEATURE_3D
#include "mesh.h"
#include "vu_layout.h"

#include <math.h>
#include <string.h>
#include <timer.h>
#include <gif_tags.h>
#include <gs_gp.h>

enum {
    MAX_BATCH = P2E_MAX_BATCH_VERTICES,
    HEADER_QW = 2, // batch header, then MSCAL
    BATCH_QW = 4 + 1 + HEADER_QW, // REF tags, CNT tag and its data
    LIST_QW = 4096 // prebuilt batch lists
};
P2E_STATIC_ASSERT(batch_fits, MAX_BATCH == VU_IN_UV - VU_IN_POSITION &&
                                  VU_BASE + 2 * VU_IN_QW <= VU_POLY_A &&
                                  VU_OUT_B + 1 + 3 * VU_OUT_VERTICES <= 1024);
// World matrices come from the arena and are copied as quadwords.
P2E_STATIC_ASSERT(matrix_alignment, P2E_ALIGN % 16 == 0);
typedef unsigned Qword __attribute__((mode(TI), may_alias));

typedef union {
    float f[4];
    uint32_t i[4];
} Quad;

// A plane in object space, its normal unscaled: a sphere test compares squares.
typedef struct {
    float p[4], n2;
} Plane;

static const P2ePak *pak;
static P2eMat4 view_projection __attribute__((aligned(16)));
static const P2eEnvironment *environment;
static const Quad planes[6] = {
    {{0, 0, 1, 1}}, {{0, 0, -1, 1}},
    {{1, 0, 0, GUARD_X}}, {{-1, 0, 0, GUARD_X}},
    {{0, 1, 0, GUARD_Y}}, {{0, -1, 0, GUARD_Y}}
};
static int open;
static MeshStats frame;
static uint64_t state_key, state_tex0;
static int clamped; // the image clamps top and bottom: set for the sky alone
static Quad constants[VU_INSTANCE_QW] __attribute__((aligned(16)));
// What `constants`, apart from the matrices, were built from this frame.
static uint32_t constant_flags, constant_color;
static int constant_textured; // -1: nothing built yet
#ifndef P2E_EE_ONLY
// VIF1 lists that draw every batch of a mesh unclipped, built on first use.
// A list points into the mesh data, so it lasts as long as the scene: the next
// scene's group is read over the same memory.
static qword_t lists[LIST_QW] __attribute__((aligned(64)));
static struct { uint16_t at, qwc; } built[P2E_MAX_ASSETS][2]; // unlit, lit
static unsigned lists_used;
#endif

#if P2E_FEATURE_SKINNING
// The skinned streams of one frame. mesh_end waits for VU1 and the GIF, so the
// next frame may fill it from the start; within a frame an instance never
// writes over another's. Each takes whole cache lines, hence the slack.
enum { SKIN_POOL_VERTICES = P2E_MAX_SKINNED_VERTICES + 4 * P2E_MAX_SKINNED };
static float skin_pool[SKIN_POOL_VERTICES * 8] __attribute__((aligned(64)));
static unsigned skin_used;

float *mesh_skin_streams(uint32_t vertices)
{
    if (vertices > SKIN_POOL_VERTICES - skin_used) return NULL;
    float *at = skin_pool + 8u * skin_used;
    skin_used += (vertices + 3u) & ~3u;
    return at;
}
#endif

// The batch spheres decide what is culled or clipped, so they must be true.
#if P2E_FEATURE_SECTORS
void mesh_forget(void)
{
#ifndef P2E_EE_ONLY
    memset(built, 0, sizeof built);
    lists_used = 0;
#endif
}
#endif

const char *mesh_init(const P2ePak *data)
{
    pak = data;
#ifndef P2E_EE_ONLY
    // Between frames, so VIF1 is not reading them. Rebuilt on first use.
    memset(built, 0, sizeof built);
    lists_used = 0;
#endif
    for (unsigned a = 0; a < data->header->asset_count; ++a) {
        if (data->entries[a].type != P2E_ASSET_MESH) continue;
        const P2eMeshHeader *h = p2e_pak_blob(data, a);
        if (!h) continue; // another scene's group; checked when that one is loaded
        const uint8_t *base = (const uint8_t *)h;
        const float *p = (const float *)(base + h->position_offset);
        const float *s = (const float *)(base + h->batch_bounds_offset);
        for (unsigned i = 0; i < h->vertex_count; ++i, p += 4) {
            const float *b = s + 4 * (i / h->batch_vertex_count);
            float x = p[0] - b[0], y = p[1] - b[1], z = p[2] - b[2];
            float r = b[3] * 1.001f + 0.001f;
            if (!(x * x + y * y + z * z <= r * r) || p[3] != 1.0f)
                return "Mesh batch bounds do not contain the vertices";
            // Testing the whole mesh at once relies on its sphere as well.
            x = p[0] - h->bounds_center[0];
            y = p[1] - h->bounds_center[1];
            z = p[2] - h->bounds_center[2];
            r = h->bounds_radius * 1.001f + 0.001f;
            if (!(x * x + y * y + z * z <= r * r))
                return "Mesh bounds do not contain the vertices";
        }
    }
    return NULL;
}

void mesh_view(const P2eView *view)
{
    environment = view->environment;
    P2eMat4 p = {0};
    p.m[5] = 1.0f / tanf(view->fov_y * 0.5f);
    p.m[0] = p.m[5] * 0.75f;
    p.m[10] = (view->far_z + view->near_z) / (view->near_z - view->far_z);
    p.m[11] = -1;
    p.m[14] = 2 * view->near_z * view->far_z / (view->near_z - view->far_z);
    p2e_mat4_mul(&view_projection, &p, &view->view);
}

static void begin(void)
{
    open = 1;
    frame = (MeshStats){0};
    state_key = ~0ull;
    clamped = 0;
    constant_textured = -1;
    vu_begin();
    vu_data(0, VIF_FLUSHA, VIF_STCYCL_1_1);
#ifndef P2E_EE_ONLY
    vu_data(0, VIF_BASE(VU_BASE), VIF_OFFSET(VU_IN_QW));
    Quad *q = (Quad *)vu_data(VU_FRAME_QW, VIF_NOP,
                              VIF_UNPACK_V4_32(VU_PLANES, VU_FRAME_QW, 0));
    if (!q) return;
    memset(q, 0, VU_FRAME_QW * sizeof *q);
    memcpy(q, planes, sizeof planes);
    Quad *tag = &q[VU_GIFTAG - VU_PLANES];
    u64 gif = GIF_SET_TAG(0, 0, 0, 0, GIF_FLG_PACKED, 3);
    u64 regs = GIF_REG_ST | (GIF_REG_RGBAQ << 4) | (GIF_REG_XYZF2 << 8);
    memcpy(&tag->i[0], &gif, 8);
    memcpy(&tag->i[2], &regs, 8);
    q[VU_ONE_EOP - VU_PLANES].i[0] = 0x8000;
    for (int k = 0; k < 4; ++k) {
        q[VU_HALF - VU_PLANES].f[k] = 0.5f;
        q[VU_WHITE - VU_PLANES].i[k] = 255;
    }
    q[VU_GUARD - VU_PLANES] = (Quad){{GUARD_X, GUARD_X, GUARD_Y, GUARD_Y}};
    q[VU_COLX - VU_PLANES] = (Quad){{1, -1, 0, 0}};
    q[VU_COLY - VU_PLANES] = (Quad){{0, 0, 1, -1}};
    q = (Quad *)vu_data(2, VIF_NOP, VIF_UNPACK_V4_32(VU_COUNTERS, 2, 0));
    if (q) memset(q, 0, 2 * sizeof *q);
#endif
}

static void direct(const void *data, unsigned qwc)
{
    qword_t *q = vu_data(qwc, VIF_FLUSH, VIF_DIRECT(qwc));
    if (!q) return;
    memcpy(q, data, qwc * 16);
    frame.direct_qw += qwc;
}

// GS registers of a material. Everything queued before is finished first.
static void material(const MeshTargets *targets, const P2eMeshDraw *draw, int fog)
{
    uint32_t flags = draw->flags;
    int textured = draw->texture != P2E_NONE;
    int test = (flags & P2E_MAT_ALPHA_TEST) != 0;
    int additive = (flags & P2E_MAT_ADDITIVE) != 0;
    int blended = (flags & (P2E_MAT_BLEND | P2E_MAT_ADDITIVE)) != 0;
    int sky = (flags & P2E_MAT_SKY) != 0; // no depth write; the image does not wrap up and down
    // Texels below half alpha, scaled by the instance alpha the GS also sees.
    unsigned ref = test ? (draw->color[3] * 64u + 127) / 255 : 0;
    u64 tex0 = textured ? targets->tex0[draw->texture] : 0;
    u64 key = (u64)textured | (test << 1) | (blended << 2) | (additive << 3) |
              ((u64)fog << 4) | ((u64)sky << 5) | ((u64)ref << 8);
    if (key == state_key && tex0 == state_tex0) return;
    if (textured && (tex0 != state_tex0 || state_key == ~0ull)) ++frame.tex_binds;
    state_key = key;
    state_tex0 = tex0;

    struct { u64 data, address; } packet[8] __attribute__((aligned(16)));
    unsigned n = 1;
#define REG(a, v) (packet[n].data = (v), packet[n++].address = (a))
    if (textured) REG(GS_REG_TEX0, tex0);
    REG(GS_REG_TEST, GS_SET_TEST(1, test && ref ? 5 : 6, ref, 0, 0, 0, 1, 3));
    REG(GS_REG_ZBUF, targets->zbuf | ((u64)(blended || sky) << 32));
    if (sky != clamped) {
        REG(GS_REG_CLAMP, sky ? GS_SET_CLAMP(0, 1, 0, 0, 0, 0) : 0);
        clamped = sky;
    }
    REG(GS_REG_ALPHA, additive ? GS_SET_ALPHA(0, 2, 0, 1, 0) : GS_SET_ALPHA(0, 1, 0, 1, 0));
    const uint8_t *c = environment->fog_color;
    REG(GS_REG_FOGCOL, additive ? 0 : c[0] | (c[1] << 8) | ((u64)c[2] << 16));
    // Gouraud, alpha blending on: source over unless additive, as the preview.
    REG(GS_REG_PRIM, GS_SET_PRIM(GIF_PRIM_TRIANGLE, 1, textured, fog, 1, 0, 0, 0, 0));
#undef REG
    packet[0].data = GIF_SET_TAG(n - 1, 1, 0, 0, GIF_FLG_PACKED, 1);
    packet[0].address = GIF_REG_AD;
    direct(packet, n);
}

// out = a * b with the operations of p2e_mat4_mul, so the same bits come out,
// but unrolled and without its temporary copy. VU0 would be quicker still and
// rounds differently, which moved edge pixels.
static void multiply(P2eMat4 *restrict out, const P2eMat4 *a, const P2eMat4 *b)
{
#pragma GCC unroll 4
    for (int c = 0; c < 4; ++c) {
        float x = b->m[4*c], y = b->m[4*c+1], z = b->m[4*c+2], w = b->m[4*c+3];
#pragma GCC unroll 4
        for (int row = 0; row < 4; ++row)
            out->m[4*c+row] = a->m[row] * x + a->m[4+row] * y + a->m[8+row] * z + a->m[12+row] * w;
    }
}

static void copy_qwords(void *to, const void *from, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) ((Qword *)to)[i] = ((const Qword *)from)[i];
}

// Fills `constants` for a draw. Only the matrices differ between instances that
// share flags, texturing and tint; returns nonzero if anything else changed.
static int instance_constants(const P2eMeshDraw *draw, const P2eMat4 *mvp, int fog)
{
    const P2eEnvironment *e = environment;
    int textured = draw->texture != P2E_NONE;
    uint32_t color;
    memcpy(&color, draw->color, sizeof color);
    int changed = textured != constant_textured || draw->flags != constant_flags ||
                  color != constant_color;
    Quad *q = constants;
    if (changed) {
        constant_textured = textured;
        constant_flags = draw->flags;
        constant_color = color;
        float unity = textured ? 128.0f : 255.0f;
        memset(q, 0, sizeof constants);
        q[VU_SCALE] = (Quad){{320, -224, -32767.5f, 0}};
        // GS samples at integer pixel centres, GL at half: hence 2047.5. The 1/32
        // makes the truncation to 12.4 round.
        q[VU_OFFSET] = (Quad){{2047.53125f, 2047.53125f, 32768, 0}};
        q[VU_FLAGS].i[0] = !(draw->flags & P2E_MAT_DOUBLE_SIDED);
        q[VU_FLAGS].i[1] = (draw->flags & P2E_MAT_LIT) != 0;
        for (int k = 0; k < 4; ++k) {
            q[VU_TINT].f[k] = draw->color[k] * (k < 3 ? unity : 128.0f) / (255.0f * 255.0f);
            q[VU_CMAX].f[k] = k < 3 ? unity : 128.0f;
        }
        for (int k = 0; k < 3; ++k) {
            q[VU_AMBIENT].f[k] = e->ambient[k];
            q[VU_SUN].f[k] = e->sun_color[k];
            q[VU_SUNDIR].f[k] = e->sun_direction[k];
        }
        q[VU_FOG] = fog ? (Quad){{e->fog_end, 255.0f / (e->fog_end - e->fog_start), 0, 255}}
                        : (Quad){{0, 0, 255, 255}};
    }
    copy_qwords(q + VU_MVP, mvp->m, 4);
    copy_qwords(q + VU_WORLD, draw->world->m, 3); // read only when lit
    return changed;
}

#ifndef P2E_EE_ONLY
// VU1 keeps the constants between batches, so an instance like the last one
// sends only its matrices. FLUSHE waits for the batches still using them.
static void upload_constants(int all)
{
    unsigned first = all ? VU_INSTANCE_QW : 4;
    qword_t *q = vu_data(first, VIF_FLUSHE, VIF_UNPACK_V4_32(VU_MVP, first, 0));
    if (!q) return;
    copy_qwords(q, constants, first);
    if (!all && constants[VU_FLAGS].i[1]) {
        q = vu_data(3, VIF_NOP, VIF_UNPACK_V4_32(VU_WORLD, 3, 0));
        if (q) copy_qwords(q, constants + VU_WORLD, 3);
    }
}
#endif

// Clip planes of the frustum (6) then the guard band (4) in object space.
static void object_planes(Plane out[10], const P2eMat4 *mvp)
{
    for (int j = 0; j < 4; ++j) {
        float x = mvp->m[4*j], y = mvp->m[4*j+1], z = mvp->m[4*j+2], w = mvp->m[4*j+3];
        float gx = GUARD_X * w, gy = GUARD_Y * w;
        out[0].p[j] = w + x;
        out[1].p[j] = w - x;
        out[2].p[j] = w + y;
        out[3].p[j] = w - y;
        out[4].p[j] = w + z;
        out[5].p[j] = w - z;
        out[6].p[j] = gx + x;
        out[7].p[j] = gx - x;
        out[8].p[j] = gy + y;
        out[9].p[j] = gy - y;
    }
    for (int i = 0; i < 10; ++i) {
        const float *p = out[i].p;
        out[i].n2 = p[0] * p[0] + p[1] * p[1] + p[2] * p[2];
    }
}

enum { CULLED, INSIDE, CLIPPING };

static float distance(const Plane *plane, const float *sphere)
{
    const float *p = plane->p;
    return p[0] * sphere[0] + p[1] * sphere[1] + p[2] * sphere[2] + p[3];
}

static int classify(const Plane p[10], const float *sphere)
{
    float r = sphere[3] * 1.001f + 0.001f, r2 = r * r;
    int result = INSIDE;
    for (int i = 0; i < 10; ++i) {
        float d = distance(&p[i], sphere);
        int clear = d * d >= r2 * p[i].n2; // the sphere does not cross the plane
        if (i < 6 && d < 0 && clear) return CULLED;
        if (i >= 4 && !(d >= 0 && clear)) result = CLIPPING; // near, far and the guard band
    }
    return result;
}

// Whether no batch of a mesh can need clipping, and with `sides` none can be
// culled either, judged from its sphere without building the object planes. The
// sum of two row lengths bounds a side plane normal from above, so this may say
// no for a mesh that is inside, never yes for one that is not. Near and far
// need their own lengths: the w and z rows almost cancel there.
static int all_inside(const P2eMat4 *mvp, const float *center, float radius, int sides)
{
    const float *m = mvp->m;
    float r = radius * 1.001f + 0.001f, c[4];
    for (int i = 0; i < 4; ++i)
        c[i] = m[i] * center[0] + m[4+i] * center[1] + m[8+i] * center[2] + m[12+i];
    float w = c[3];
    for (int far = 0; far < 2; ++far) {
        float sign = far ? -1 : 1, x = m[3] + sign * m[2], y = m[7] + sign * m[6], z = m[11] + sign * m[10];
        float d = w + sign * c[2];
        if (!(d >= 0 && d * d >= r * r * (x * x + y * y + z * z))) return 0;
    }
    float nx = __builtin_sqrtf(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]);
    float ny = __builtin_sqrtf(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);
    float nw = __builtin_sqrtf(m[3] * m[3] + m[7] * m[7] + m[11] * m[11]);
    float gx = sides ? 1 : GUARD_X, gy = sides ? 1 : GUARD_Y;
    return gx * w - __builtin_fabsf(c[0]) >= r * (gx * nw + nx) &&
           gy * w - __builtin_fabsf(c[1]) >= r * (gy * nw + ny);
}

#ifdef P2E_EE_ONLY

// The EE reference: the same steps in the same order as draw.vcl.
typedef struct {
    Quad clip, stq, color;
} Corner;

static Quad staging[1 + 3 * VU_OUT_VERTICES] __attribute__((aligned(16)));
static unsigned staged;

static void flush_triangles(void)
{
    if (!staged) return;
    u64 gif = GIF_SET_TAG(staged, 1, 0, 0, GIF_FLG_PACKED, 3);
    u64 regs = GIF_REG_ST | (GIF_REG_RGBAQ << 4) | (GIF_REG_XYZF2 << 8);
    memcpy(&staging[0].i[0], &gif, 8);
    memcpy(&staging[0].i[2], &regs, 8);
    direct(staging, 1 + 3 * staged);
    staged = 0;
}

static float dot4(const float *a, const float *b)
{
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];
}

static float limit(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static void transform(Quad *out, const float *p)
{
    const float *m = constants[VU_MVP].f;
    for (int k = 0; k < 4; ++k)
        out->f[k] = m[k] * p[0] + m[4+k] * p[1] + m[8+k] * p[2] + m[12+k];
}

// Bit per plane the point is outside of: frustum x/y, near/far, guard band.
static unsigned outside(const float *c, float gx, float gy)
{
    float w = c[3];
    return (w + c[0] < 0) | (w - c[0] < 0) << 1 | (w + c[1] < 0) << 2 | (w - c[1] < 0) << 3 |
           (w + c[2] < 0) << 4 | (w - c[2] < 0) << 5 |
           (gx * w + c[0] < 0) << 6 | (gx * w - c[0] < 0) << 7 |
           (gy * w + c[1] < 0) << 8 | (gy * w - c[1] < 0) << 9;
}

static void shade(Corner *v, const float *uv, const float *normal, const uint8_t *color)
{
    const float *tint = constants[VU_TINT].f, *cmax = constants[VU_CMAX].f;
    float light[3] = {1, 1, 1};
    if (constants[VU_FLAGS].i[1]) {
        float n[3];
        for (int k = 0; k < 3; ++k)
            n[k] = constants[VU_WORLD].f[k] * normal[0] + constants[VU_WORLD+1].f[k] * normal[1] +
                   constants[VU_WORLD+2].f[k] * normal[2];
        const float *s = constants[VU_SUNDIR].f;
        float length = n[0]*n[0] + n[1]*n[1] + n[2]*n[2];
        float d = (n[0]*s[0] + n[1]*s[1] + n[2]*s[2]) * (length > 0 ? 1.0f / sqrtf(length) : 0);
        if (d < 0) d = 0;
        for (int k = 0; k < 3; ++k)
            light[k] = constants[VU_AMBIENT].f[k] + constants[VU_SUN].f[k] * d;
    }
    for (int k = 0; k < 4; ++k) {
        float c = (color ? color[k] : 255) * tint[k];
        if (k < 3) c *= light[k];
        v->color.f[k] = c < cmax[k] ? c : cmax[k];
    }
    const float *fog = constants[VU_FOG].f;
    v->stq = (Quad){{uv[0], uv[1], 1,
                     limit((fog[0] - v->clip.f[3]) * fog[1] + fog[2], 0, fog[3])}};
}

static int clip_polygon(Corner work[2][VU_POLY_VERTICES], const Corner **result)
{
    Corner *in = work[0], *out = work[1];
    int n = 3;
    for (int plane = 0; plane < 6; ++plane) {
        int m = 0;
        const Corner *previous = &in[n - 1];
        float d0 = dot4(planes[plane].f, previous->clip.f);
        for (int i = 0; i < n; ++i) {
            const Corner *current = &in[i];
            float d1 = dot4(planes[plane].f, current->clip.f);
            if ((d0 < 0) != (d1 < 0) && m < VU_POLY_VERTICES) {
                // From the inside end, so shared edges agree.
                const Corner *a = d0 < 0 ? current : previous, *b = d0 < 0 ? previous : current;
                float t = d0 < 0 ? d1 / (d1 - d0) : d0 / (d0 - d1);
                const float *from = a->clip.f, *to = b->clip.f;
                float *dest = out[m++].clip.f;
                for (int k = 0; k < 12; ++k) dest[k] = from[k] + (to[k] - from[k]) * t;
            }
            if (!(d1 < 0) && m < VU_POLY_VERTICES) out[m++] = *current;
            previous = current;
            d0 = d1;
        }
        if (m < 3) return 0;
        n = m;
        Corner *swap = in;
        in = out;
        out = swap;
    }
    *result = in;
    return n;
}

static void emit_vertex(const Corner *v)
{
    float q = 1.0f / v->clip.f[3];
    const float *scale = constants[VU_SCALE].f, *origin = constants[VU_OFFSET].f;
    Quad *out = &staging[1 + 3 * staged++];
    out[0] = (Quad){{v->stq.f[0] * q, v->stq.f[1] * q, q, 0}};
    for (int k = 0; k < 4; ++k) out[1].i[k] = (uint32_t)(v->color.f[k] + 0.5f);
    for (int k = 0; k < 3; ++k)
        out[2].i[k] = (uint32_t)(int32_t)((origin[k] + scale[k] * (v->clip.f[k] * q)) * 16);
    out[2].i[3] = (uint32_t)(int32_t)(v->stq.f[3] * 16);
}

static void triangle(const float *position, const float *uv, const float *normal,
                     const uint8_t *color, int full)
{
    Corner work[2][VU_POLY_VERTICES];
    Corner *v = work[0];
    unsigned all = 0x3f, any = 0;
    for (int i = 0; i < 3; ++i) {
        transform(&v[i].clip, position + 4*i);
        if (!full) continue;
        unsigned code = outside(v[i].clip.f, GUARD_X, GUARD_Y);
        all &= code;
        any |= code & 0x3f0;
    }
    if (full && all) return;
    if (constants[VU_FLAGS].i[0]) { // homogeneous back-face test on (x, y, w)
        const float *a = v[0].clip.f, *b = v[1].clip.f, *c = v[2].clip.f;
        float det = a[0] * (b[1]*c[3] - b[3]*c[1]) + a[1] * (b[3]*c[0] - b[0]*c[3]) +
                    a[3] * (b[0]*c[1] - b[1]*c[0]);
        if (det < 0) return;
    }
    for (int i = 0; i < 3; ++i)
        shade(&v[i], uv + 4*i, normal + 4*i, color ? color + 4*i : NULL);
    const Corner *polygon = v;
    int n = 3;
    if (any) {
        n = clip_polygon(work, &polygon);
        if (!n) return;
        ++frame.clipped;
    }
    if (staged + 3 * (n - 2) > VU_OUT_VERTICES) flush_triangles();
    for (int i = 2; i < n; ++i) {
        emit_vertex(&polygon[0]);
        emit_vertex(&polygon[i - 1]);
        emit_vertex(&polygon[i]);
        ++frame.triangles;
    }
}

// The streams of one batch: 16 bytes a vertex, and 4 of colour or none.
static void batch(const float *position, const float *uv, const float *normal, const uint8_t *color,
                  unsigned count, int full)
{
    for (unsigned i = 0; i < count; i += 3)
        triangle(position + 4*i, uv + 4*i, normal + 4*i, color ? color + 4*i : NULL, full);
    flush_triangles();
}

#else

// The tags that unpack one batch and run it. `last` is the tag that carries the
// header: CNT to continue, RET to end a list.
static qword_t *batch_tags(qword_t *q, const float *position, const float *uv,
                           const float *normal, const uint8_t *color, unsigned count,
                           int full, int lit, unsigned last)
{
    vu_tag(q++, count, VU_TAG_REF, position, VIF_NOP,
           VIF_UNPACK_V4_32(VU_IN_POSITION, count, VIF_TOPS));
    vu_tag(q++, count, VU_TAG_REF, uv, VIF_NOP,
           VIF_UNPACK_V4_32(VU_IN_UV, count, VIF_TOPS));
    if (lit)
        vu_tag(q++, count, VU_TAG_REF, normal, VIF_NOP,
               VIF_UNPACK_V4_32(VU_IN_NORMAL, count, VIF_TOPS));
    if (color) {
        // Whole quadwords: up to three unused colours may follow the last one.
        unsigned rounded = (count + 3) & ~3u;
        vu_tag(q++, rounded / 4, VU_TAG_REF, color, VIF_NOP,
               VIF_UNPACK_V4_8(VU_IN_COLOR, rounded, VIF_TOPS));
    }
    vu_tag(q++, HEADER_QW, last, 0, VIF_NOP, VIF_UNPACK_V4_32(VU_IN_HEADER, 1, VIF_TOPS));
    Quad *data = (Quad *)q;
    data[0] = (Quad){.i = {count, full, color != NULL, 0}};
    data[1] = (Quad){.i = {VIF_MSCAL_0, VIF_NOP, VIF_NOP, VIF_NOP}};
    return q + HEADER_QW;
}

static void batch(const float *position, const float *uv, const float *normal, const uint8_t *color,
                  unsigned count, int full)
{
    qword_t *q = vu_space(BATCH_QW);
    if (q) vu_commit(batch_tags(q, position, uv, normal, color, count, full,
                                constants[VU_FLAGS].i[1], VU_TAG_CNT));
}

// Draws every batch of a mesh unclipped with one CALL. Returns 0 if the mesh
// has no list and there is no room for one.
static int call_list(uint32_t asset, const P2eMeshHeader *h, unsigned batches)
{
    int lit = constants[VU_FLAGS].i[1];
    if (!built[asset][lit].qwc) {
        if (!batches || batches > (LIST_QW - lists_used) / BATCH_QW) return 0;
        qword_t *start = lists + lists_used, *q = start;
        for (unsigned b = 0, first = 0; b < batches; ++b, first += h->batch_vertex_count) {
            unsigned count = h->vertex_count - first;
            if (count > h->batch_vertex_count) count = h->batch_vertex_count;
            const uint8_t *base = (const uint8_t *)h;
            q = batch_tags(q, (const float *)(base + h->position_offset) + 4 * first,
                           (const float *)(base + h->uv_offset) + 4 * first,
                           (const float *)(base + h->normal_offset) + 4 * first,
                           h->color_offset ? base + h->color_offset + 4 * first : NULL, count, 0, lit,
                           b + 1 == batches ? VU_TAG_RET : VU_TAG_CNT);
        }
        built[asset][lit].at = lists_used;
        built[asset][lit].qwc = q - start;
        lists_used = q - lists; // the next kick writes it back from the cache
    }
    vu_call(lists + built[asset][lit].at, built[asset][lit].qwc);
    return 1;
}

#endif

// State and constants, sent only for meshes that draw something.
static void prepare(const MeshTargets *targets, const P2eMeshDraw *draw, const P2eMat4 *mvp)
{
    int fog = !(draw->flags & P2E_MAT_NO_FOG) && environment->fog_end > environment->fog_start;
    material(targets, draw, fog);
    int changed = instance_constants(draw, mvp, fog);
#ifndef P2E_EE_ONLY
    upload_constants(changed);
#else
    (void)changed;
#endif
}

void mesh_draw(const MeshTargets *targets, const P2eMeshDraw *draw)
{
    u64 start = GetTimerSystemTime();
    if (!open) begin();
    uint64_t waited = vu_waited();
    const P2eMeshHeader *h = p2e_pak_blob(pak, draw->mesh);
    const uint8_t *base = (const uint8_t *)h;
    const float *spheres = (const float *)(base + h->batch_bounds_offset);
    // A skinned draw brings its own streams. The cooked batch spheres and the
    // prebuilt list describe the asset's, so neither is used for it.
    const int skinned = draw->positions != NULL;
    const float *position = skinned ? draw->positions : (const float *)(base + h->position_offset);
    const float *normal = skinned ? draw->normals : (const float *)(base + h->normal_offset);
    const float *center = skinned ? draw->bounds : h->bounds_center;
    const float radius = skinned ? draw->bounds[3] : h->bounds_radius;
    P2eMat4 mvp __attribute__((aligned(16)));
    multiply(&mvp, &view_projection, draw->world);
    unsigned batches = (h->vertex_count + h->batch_vertex_count - 1) / h->batch_vertex_count;
    ++frame.meshes;
    frame.batches += batches;

    // The mesh as a whole first: a single batch has nothing left to cull, more
    // need the whole mesh in view to skip their own tests.
    int inside = all_inside(&mvp, center, radius, batches > 1);
    Plane object[10];
    int whole = CLIPPING; // of a skinned mesh that is not all inside
    if (!inside) {
        object_planes(object, &mvp);
        if (skinned) {
            const float sphere[4] = {center[0], center[1], center[2], radius};
            whole = classify(object, sphere);
        }
    }
    int ready = 0;
#ifndef P2E_EE_ONLY
    if (inside && batches) {
        prepare(targets, draw, &mvp);
        ready = 1;
        if (!skinned && call_list(draw->mesh, h, batches)) {
            frame.inside += batches;
            frame.input_triangles += h->vertex_count / 3;
            batches = 0;
        }
    }
#endif
    for (unsigned first = 0, b = 0; b < batches; first += h->batch_vertex_count, ++b) {
        unsigned count = h->vertex_count - first;
        if (count > h->batch_vertex_count) count = h->batch_vertex_count;
        int kind = inside ? INSIDE : skinned ? whole : classify(object, spheres + 4*b);
        if (kind == CULLED) {
            ++frame.culled;
            continue;
        }
        if (kind == INSIDE) ++frame.inside;
        else ++frame.clipping;
        if (!ready) {
            prepare(targets, draw, &mvp);
            ready = 1;
        }
        frame.input_triangles += count / 3;
        batch(position + 4 * first, (const float *)(base + h->uv_offset) + 4 * first, normal + 4 * first,
              h->color_offset ? base + h->color_offset + 4 * first : NULL, count, kind == CLIPPING);
    }
    frame.build_ticks += GetTimerSystemTime() - start - (vu_waited() - waited);
}

#if P2E_FEATURE_PARTICLES
// World particles (C21) are batches of quads the portable runtime has already
// turned to the camera: unlit, one texture, a colour per vertex.
void mesh_particles(const MeshTargets *targets, const P2eParticleDraw *particles)
{
    static float uv[MAX_BATCH * 4] __attribute__((aligned(16)));
    static const float corner[6][2] = P2E_PARTICLE_UV;
    static const P2eMat4 identity __attribute__((aligned(16))) =
        {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    static const uint8_t white[4] = {255, 255, 255, 255};
    u64 start = GetTimerSystemTime();
    if (!open) begin();
    uint64_t waited = vu_waited();
    if (uv[2] == 0.0f) // filled once
        for (unsigned i = 0; i < MAX_BATCH; ++i) {
            uv[4 * i] = corner[i % 6][0];
            uv[4 * i + 1] = corner[i % 6][1];
            uv[4 * i + 2] = 1.0f;
        }
    P2eMat4 mvp __attribute__((aligned(16)));
    multiply(&mvp, &view_projection, &identity);
    Plane object[10];
    object_planes(object, &mvp);
    const int kind = classify(object, particles->bounds);
    const unsigned vertices = 6 * particles->count, batches = (vertices + MAX_BATCH - 1) / MAX_BATCH;
    frame.batches += batches;
    if (kind == CULLED) {
        frame.culled += batches;
    } else {
        const P2eMeshDraw draw = {0, particles->texture, particles->flags, &identity, white, NULL, NULL, NULL};
        prepare(targets, &draw, &mvp);
        for (unsigned first = 0; first < vertices; first += MAX_BATCH) {
            const unsigned count = vertices - first < MAX_BATCH ? vertices - first : MAX_BATCH;
            if (kind == INSIDE) ++frame.inside;
            else ++frame.clipping;
            frame.input_triangles += count / 3;
            // Unlit: the normals are never read.
            batch(particles->positions + 4 * first, uv, particles->positions + 4 * first,
                  particles->colors + 4 * first, count, kind == CLIPPING);
        }
    }
    frame.build_ticks += GetTimerSystemTime() - start - (vu_waited() - waited);
}
#endif

const char *mesh_end(MeshStats *stats)
{
#if P2E_FEATURE_SKINNING
    skin_used = 0; // read by nothing once the chain below has finished
#endif
    if (!open) {
        *stats = (MeshStats){0};
        return NULL;
    }
    open = 0;
    if (clamped) { // only the sky was drawn: give 2D its repeating textures back
        static const u64 repeat[4] __attribute__((aligned(16))) = {
            GIF_SET_TAG(1, 1, 0, 0, GIF_FLG_PACKED, 1), GIF_REG_AD, 0, GS_REG_CLAMP};
        direct(repeat, 2);
        clamped = 0;
    }
    const char *error = vu_end(&frame.chain);
    if (!error) {
#ifndef P2E_EE_ONLY
        const uint32_t *counters = vu_memory(VU_COUNTERS);
        frame.triangles = counters[0] & 0xffff; // 16-bit VU integers
        frame.clipped = counters[1] & 0xffff;
#endif
    }
    *stats = frame;
    return error;
}
#endif
