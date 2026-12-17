/* Queries against the static triangle grid and the moving boxes. No infinities
 * or NaNs are produced: the EE FPU has neither. */
#include <math.h>
#include <string.h>
#include "internal.h"
#include "p2e/query.h"

typedef struct Grid {
    const P2eCollisionHeader *header;
    const float *triangles;
    const uint32_t *cells;
    const uint16_t *indices;
} Grid;

static int open_grid(const P2eWorld *w, Grid *g)
{
    const uint8_t *blob;
    if (w->scene->collision == P2E_NONE) return 0;
    blob = (const uint8_t *)p2e_pak_blob(w->pak, w->scene->collision);
    g->header = (const P2eCollisionHeader *)blob;
    g->triangles = (const float *)(blob + g->header->triangle_offset);
    g->cells = (const uint32_t *)(blob + g->header->cell_offset);
    g->indices = (const uint16_t *)(blob + g->header->index_offset);
    return 1;
}

/* The cells a world-space x/z rectangle touches; 0 if it misses the grid. */
static int cell_range(const Grid *g, float x0, float z0, float x1, float z1, int range[4])
{
    const P2eCollisionHeader *h = g->header;
    const float inv = 1.0f / h->cell_size;
    const float a = (x0 - h->origin[0]) * inv, b = (z0 - h->origin[1]) * inv;
    const float c = (x1 - h->origin[0]) * inv, d = (z1 - h->origin[1]) * inv;
    if (c < 0.0f || d < 0.0f || a >= (float)h->columns || b >= (float)h->rows) return 0;
    range[0] = (int)p2e_clamp(a, 0.0f, (float)(h->columns - 1u));
    range[1] = (int)p2e_clamp(b, 0.0f, (float)(h->rows - 1u));
    range[2] = (int)p2e_clamp(c, 0.0f, (float)(h->columns - 1u));
    range[3] = (int)p2e_clamp(d, 0.0f, (float)(h->rows - 1u));
    return 1;
}

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void sub(float out[3], const float a[3], const float b[3])
{
    out[0] = a[0] - b[0];
    out[1] = a[1] - b[1];
    out[2] = a[2] - b[2];
}

static void cross(float out[3], const float a[3], const float b[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

/* Closest point of triangle abc to p (Ericson, Real-Time Collision Detection 5.1.5). */
static void closest_on_triangle(float out[3], const float p[3], const float a[3], const float b[3], const float c[3])
{
    float ab[3], ac[3], ap[3], bp[3], cp[3];
    float d1, d2, d3, d4, d5, d6, va, vb, vc, s, t, denom;
    int k;
    sub(ab, b, a);
    sub(ac, c, a);
    sub(ap, p, a);
    d1 = dot(ab, ap);
    d2 = dot(ac, ap);
    s = t = 0.0f;
    if (!(d1 <= 0.0f && d2 <= 0.0f)) {
        sub(bp, p, b);
        d3 = dot(ab, bp);
        d4 = dot(ac, bp);
        sub(cp, p, c);
        d5 = dot(ab, cp);
        d6 = dot(ac, cp);
        va = d3 * d6 - d5 * d4;
        vb = d5 * d2 - d1 * d6;
        vc = d1 * d4 - d3 * d2;
        if (d3 >= 0.0f && d4 <= d3) {
            s = 1.0f;
        } else if (d6 >= 0.0f && d5 <= d6) {
            t = 1.0f;
        } else if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
            s = d1 - d3 > 0.0f ? d1 / (d1 - d3) : 0.0f;
        } else if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
            t = d2 - d6 > 0.0f ? d2 / (d2 - d6) : 0.0f;
        } else if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f) {
            denom = (d4 - d3) + (d5 - d6);
            t = denom > 0.0f ? (d4 - d3) / denom : 0.0f;
            s = 1.0f - t;
        } else {
            denom = va + vb + vc;
            if (denom > 0.0f || denom < 0.0f) {
                s = vb / denom;
                t = vc / denom;
            }
        }
    }
    for (k = 0; k < 3; k++) out[k] = a[k] + ab[k] * s + ac[k] * t;
}

static int push_from_triangle(float center[3], float radius, const float *tri)
{
    float point[3], away[3], e1[3], e2[3], distance2, distance, scale;
    int k;
    for (k = 0; k < 3; k++) { /* quick reject on each axis */
        const float p = center[k];
        if (p + radius < tri[k] && p + radius < tri[3 + k] && p + radius < tri[6 + k]) return 0;
        if (p - radius > tri[k] && p - radius > tri[3 + k] && p - radius > tri[6 + k]) return 0;
    }
    closest_on_triangle(point, center, tri, tri + 3, tri + 6);
    sub(away, center, point);
    distance2 = dot(away, away);
    if (distance2 >= radius * radius) return 0;
    if (distance2 > 1e-10f) {
        distance = sqrtf(distance2);
        scale = (radius - distance) / distance;
    } else { /* on the surface: leave along the face normal */
        sub(e1, tri + 3, tri);
        sub(e2, tri + 6, tri);
        cross(away, e1, e2);
        distance2 = dot(away, away);
        if (distance2 <= 1e-20f) return 0;
        scale = radius / sqrtf(distance2);
    }
    for (k = 0; k < 3; k++) center[k] += away[k] * scale;
    return 1;
}

/* World axis-aligned box of a moving collider; 0 if its entity is disabled. */
static int collider_box(const P2eWorld *w, const P2eCollider *c, float lo[3], float hi[3])
{
    const float *m = w->matrices[c->entity].m;
    int k;
    if (!w->visible[c->entity]) return 0;
    for (k = 0; k < 3; k++) {
        const float at = m[k] * c->center[0] + m[4 + k] * c->center[1] + m[8 + k] * c->center[2] + m[12 + k];
        const float half = fabsf(m[k] * c->half[0]) + fabsf(m[4 + k] * c->half[1]) + fabsf(m[8 + k] * c->half[2]);
        lo[k] = at - half;
        hi[k] = at + half;
    }
    return 1;
}

static int push_from_box(float center[3], float radius, const float lo[3], const float hi[3])
{
    float away[3], distance2, distance, best;
    int k, axis = 0;
    float side = 1.0f;
    for (k = 0; k < 3; k++) away[k] = center[k] - p2e_clamp(center[k], lo[k], hi[k]);
    distance2 = dot(away, away);
    if (distance2 >= radius * radius) return 0;
    if (distance2 > 1e-10f) {
        distance = sqrtf(distance2);
        for (k = 0; k < 3; k++) center[k] += away[k] * (radius - distance) / distance;
        return 1;
    }
    best = center[0] - lo[0];
    side = -1.0f;
    for (k = 0; k < 3; k++) { /* the centre is inside: leave through the nearest face */
        if (center[k] - lo[k] < best) {
            best = center[k] - lo[k];
            axis = k;
            side = -1.0f;
        }
        if (hi[k] - center[k] < best) {
            best = hi[k] - center[k];
            axis = k;
            side = 1.0f;
        }
    }
    center[axis] = side > 0.0f ? hi[axis] + radius : lo[axis] - radius;
    return 1;
}

int p2e_world_collide_sphere(const P2eWorld *w, float center[3], float radius)
{
    const P2eCollider *colliders = (const P2eCollider *)p2e_section(w->scene, P2E_SEC_COLLIDER);
    Grid g;
    int range[4], x, z, hit = 0;
    uint32_t i;
    if (open_grid(w, &g) && cell_range(&g, center[0] - radius, center[2] - radius, center[0] + radius, center[2] + radius, range)) {
        for (z = range[1]; z <= range[3]; z++) {
            for (x = range[0]; x <= range[2]; x++) {
                const uint32_t cell = (uint32_t)z * g.header->columns + (uint32_t)x;
                for (i = g.cells[cell]; i < g.cells[cell + 1u]; i++)
                    hit |= push_from_triangle(center, radius, g.triangles + 9u * g.indices[i]);
            }
        }
    }
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_COLLIDER); i++) {
        float lo[3], hi[3];
        if (collider_box(w, &colliders[i], lo, hi)) hit |= push_from_box(center, radius, lo, hi);
    }
    return hit;
}

/* Moller-Trumbore, both faces. */
static float ray_triangle(const float origin[3], const float direction[3], const float *tri)
{
    float e1[3], e2[3], p[3], q[3], s[3], det, inv, u, v;
    sub(e1, tri + 3, tri);
    sub(e2, tri + 6, tri);
    cross(p, direction, e2);
    det = dot(e1, p);
    if (fabsf(det) < 1e-8f) return -1.0f;
    inv = 1.0f / det;
    sub(s, origin, tri);
    u = dot(s, p) * inv;
    if (u < -1e-5f || u > 1.00001f) return -1.0f;
    cross(q, s, e1);
    v = dot(direction, q) * inv;
    if (v < -1e-5f || u + v > 1.00001f) return -1.0f;
    return dot(e2, q) * inv;
}

/* Work in the frame of the start before expanding by radius. Expanding
 * a translated box first can round a positive entry distance down to zero.
 * For new queries divide only if the crossing is in the finite interval. */
static float ray_box(const float origin[3], const float direction[3], float reach, const float lo[3], const float hi[3],
                     float radius, int legacy, float normal[3])
{
    float near_t = 0.0f, far_t = reach;
    int k, axis = -1;
    for (k = 0; k < 3; k++) {
        const float speed = fabsf(direction[k]);
        float a = lo[k] - origin[k] - radius, b = hi[k] - origin[k] + radius;
        if (speed == 0.0f || (legacy && speed < 1e-8f)) {
            if (a > 0.0f || b < 0.0f) return -1.0f;
            continue;
        }
        if (direction[k] < 0.0f) {
            const float swap = a;
            a = -b;
            b = -swap;
        }
        if (!legacy) {
            if (a > far_t * speed || b < near_t * speed) return -1.0f;
            if (a > 0.0f) a /= speed;
            b = b < far_t * speed ? b / speed : far_t;
        } else {
            a /= speed;
            b /= speed;
        }
        if (a > near_t || (!legacy && axis < 0 && a == 0.0f)) {
            near_t = a;
            axis = k;
        }
        if (b < far_t) far_t = b;
        if (near_t > far_t) return -1.0f;
    }
    normal[0] = normal[1] = normal[2] = 0.0f;
    if (axis >= 0) normal[axis] = direction[axis] > 0.0f ? -1.0f : 1.0f;
    return near_t;
}

typedef struct Cast {
    const float *start, *dir;
    float best, min_y, radius;
    P2eQueryHit *hit;
    int legacy, invalid;
    float bounds_at, lo[3], hi[3];
} Cast;

static void contact(Cast *c, float t, const float n[3], uint32_t type, uint32_t index)
{
    P2eQueryHit *h = c->hit;
    if (t < 0.0f || t > c->best || n[1] < c->min_y) return;
    /* Legacy rays replace exact ties in row-major reference and box order. */
    if (!c->legacy && t == c->best && (type < h->type || (type == h->type && index >= h->index))) return;
    c->best = t;
    h->type = type;
    h->index = index;
    memcpy(h->normal, n, sizeof h->normal);
}

static int face_normal(float n[3], const float *tri, const float dir[3])
{
    float ab[3], ac[3], length;
    int k;
    sub(ab, tri + 3, tri);
    sub(ac, tri + 6, tri);
    cross(n, ab, ac);
    length = sqrtf(dot(n, n));
    if (length <= 0.0f) return 0;
    if (dot(n, dir) > 0.0f) length = -length;
    for (k = 0; k < 3; k++) n[k] /= length;
    return 1;
}

/* A moving sphere against a convex surface can only enter once. When
 * already touching it, let tangential and separating motion through. */
static void initial_contact(Cast *c, float away[3], uint32_t type, uint32_t index)
{
    const float length = sqrtf(dot(away, away));
    int k;
    if (length <= 0.0f) return;
    for (k = 0; k < 3; k++) away[k] /= length;
    if (dot(away, c->dir) < 0.0f || dot(c->dir, c->dir) == 0.0f)
        contact(c, 0.0f, away, type, index);
}

/* Enter the sphere at a vertex, or the finite cylinder along an edge.
 * Project out the edge direction and solve for entry relative to closest
 * approach, avoiding subtraction of large squared world distances. */
static void round_feature(Cast *c, const float a[3], const float *b, uint32_t type, uint32_t index)
{
    float p[3], v[3], n[3], along = 0.0f, speed = 0.0f;
    float vv, t, chord2, length;
    int k;
    sub(p, c->start, a);
    memcpy(v, c->dir, sizeof v);
    if (b) {
        float edge[3], len2;
        sub(edge, b, a);
        len2 = dot(edge, edge);
        if (len2 <= 1e-20f) return;
        along = dot(p, edge) / len2;
        speed = dot(v, edge) / len2;
        for (k = 0; k < 3; k++) {
            p[k] -= along * edge[k];
            v[k] -= speed * edge[k];
        }
    }
    vv = dot(v, v);
    if (vv <= 1e-20f) return;
    t = -dot(p, v) / vv;
    if (t < 0.0f) return;
    for (k = 0; k < 3; k++) n[k] = p[k] + t * v[k];
    chord2 = c->radius * c->radius - dot(n, n);
    if (chord2 <= 0.0f) return;
    t -= sqrtf(chord2 / vv);
    if (t < 0.0f || t > c->best) return;
    along += t * speed;
    if (along < 0.0f || along > 1.0f) return;
    for (k = 0; k < 3; k++) n[k] = p[k] + t * v[k];
    length = sqrtf(dot(n, n));
    if (length <= 0.0f || dot(n, c->dir) >= 0.0f) return;
    for (k = 0; k < 3; k++) n[k] /= length;
    contact(c, t, n, type, index);
}

/* Signed edge tests on the projected point. The normal may be flipped
 * against the motion. Do not enlarge the face by a fraction of its size. */
static int over_face(const float p[3], const float *tri, const float n[3])
{
    int i, positive = 0, negative = 0;
    for (i = 0; i < 3; i++) {
        float edge[3], rel[3], side[3], sign;
        const float *a = tri + 3 * i;
        sub(edge, tri + 3 * ((i + 1) % 3), a);
        sub(rel, p, a);
        cross(side, edge, rel);
        sign = dot(side, n);
        positive |= sign > 0.0f;
        negative |= sign < 0.0f;
        if (positive && negative) return 0;
    }
    return 1;
}

static void triangle_bounds(Cast *c)
{
    int k;
    c->bounds_at = c->best;
    for (k = 0; k < 3; k++) {
        const float a = c->start[k], b = a + c->dir[k] * c->best;
        c->lo[k] = (a < b ? a : b) - c->radius;
        c->hi[k] = (a > b ? a : b) + c->radius;
    }
}

static int outside_triangle_axis(const Cast *c, const float *tri, int axis)
{
    const float lo = c->lo[axis], hi = c->hi[axis];
    return (lo > tri[axis] && lo > tri[axis + 3] && lo > tri[axis + 6]) ||
           (hi < tri[axis] && hi < tri[axis + 3] && hi < tri[axis + 6]);
}

static void cast_triangle(Cast *c, const float *tri, uint32_t index)
{
    const float r = c->radius;
    float n[3], offset[3], point[3], dist, speed, t;
    int k;
    if (c->bounds_at != c->best) triangle_bounds(c);
    /* The grid already partitions X/Z. Try height first. */
    if (outside_triangle_axis(c, tri, 1) ||
        outside_triangle_axis(c, tri, 0) ||
        outside_triangle_axis(c, tri, 2)) return;
    if (!face_normal(n, tri, c->dir)) return;
    sub(offset, c->start, tri);
    dist = dot(offset, n);
    speed = -dot(n, c->dir);
    if (dist < -r || dist - r > speed * c->best) return;
    if (r > 0.0f && dist <= r) {
        if (over_face(c->start, tri, n)) {
            /* A nonzero signed distance fixes the side, however small.
             * Exactly coplanar uses the face opposing the motion. */
            if (dist < 0.0f)
                for (k = 0; k < 3; k++) n[k] = -n[k];
            initial_contact(c, n, P2E_QUERY_STATIC, index);
            return;
        }
        closest_on_triangle(point, c->start, tri, tri + 3, tri + 6);
        sub(offset, c->start, point);
        if (dot(offset, offset) <= r * r) {
            initial_contact(c, offset, P2E_QUERY_STATIC, index);
            return;
        }
    }
    if (speed > 0.0f && dist >= r) {
        t = (dist - r) / speed;
        for (k = 0; k < 3; k++) point[k] = c->start[k] + t * c->dir[k];
        if (over_face(point, tri, n)) {
            contact(c, t, n, P2E_QUERY_STATIC, index);
            return;
        }
    }
    if (r == 0.0f) return;
    for (k = 0; k < 3; k++) {
        round_feature(c, tri + 3 * k, NULL, P2E_QUERY_STATIC, index);
        round_feature(c, tri + 3 * k, tri + 3 * ((k + 1) % 3), P2E_QUERY_STATIC, index);
    }
}

static void sweep_box(Cast *c, const float lo[3], const float hi[3], uint32_t entity)
{
    float n[3], t;
    int k, corner;
    t = ray_box(c->start, c->dir, c->best, lo, hi, c->radius, 0, n);
    if (t < 0.0f) return;
    if (t == 0.0f) {
        float away[3], distance2;
        for (k = 0; k < 3; k++)
            away[k] = c->start[k] - p2e_clamp(c->start[k], lo[k], hi[k]);
        distance2 = dot(away, away);
        if (distance2 <= c->radius * c->radius) {
            if (distance2 == 0.0f) {
                float center[3];
                memcpy(center, c->start, sizeof center);
                push_from_box(center, c->radius, lo, hi);
                sub(away, center, c->start);
            }
            initial_contact(c, away, P2E_QUERY_BOX, entity);
            return;
        }
    }
    /* Expanded AABB entry is exact only over the original face. */
    for (k = 0; k < 3; k++) {
        const float p = c->start[k] + t * c->dir[k];
        if (n[k] == 0.0f && (p < lo[k] || p > hi[k])) break;
    }
    if (k == 3 && dot(n, c->dir) < 0.0f) {
        contact(c, t, n, P2E_QUERY_BOX, entity);
        return;
    }
    for (corner = 0; corner < 8; corner++) {
        float a[3], b[3];
        for (k = 0; k < 3; k++) a[k] = b[k] = (corner & (1 << k)) ? hi[k] : lo[k];
        round_feature(c, a, NULL, P2E_QUERY_BOX, entity);
        for (k = 0; k < 3; k++) {
            if (corner & (1 << k)) continue;
            b[k] = hi[k];
            round_feature(c, a, b, P2E_QUERY_BOX, entity);
            b[k] = lo[k];
        }
    }
}

/* Check bit patterns before arithmetic as in the PAK validator. Leave
 * headroom for differences, squared lengths and dot products. */
static int valid_scalar(float v)
{
    const float limit = P2E_QUERY_MAX;
    uint32_t bits, limit_bits;
    memcpy(&bits, &v, sizeof bits);
    memcpy(&limit_bits, &limit, sizeof limit_bits);
    /* Positive binary32 bit patterns are ordered by magnitude, with all
     * infinities and NaNs above the finite limit. */
    return (bits & 0x7fffffffu) <= limit_bits;
}

static int valid_vector(const float v[3])
{
    return v && valid_scalar(v[0]) && valid_scalar(v[1]) && valid_scalar(v[2]);
}

/* Cover small grids in full with 128 bytes of scratch. Larger grids use the
 * same traversal and can still avoid repeats among the covered indices. */
enum { TRACKED_TRIANGLES = 1024, TRIANGLE_WORDS = TRACKED_TRIANGLES / 32 };

static void visit_cell(Cast *c, const Grid *g, uint32_t cell, uint32_t tested[TRIANGLE_WORDS])
{
    uint32_t i;
    c->hit->cells++;
    for (i = g->cells[cell]; i < g->cells[cell + 1u]; i++) {
        const uint32_t index = g->indices[i];
        const float *tri = g->triangles + 9u * index;
        float n[3], t;
        c->hit->candidates++;
        if (!c->legacy) {
            /* A repeat has the same geometry and filter. The best distance
             * can only shrink, so it cannot reveal a previously pruned hit.
             * Different indices still compete on exact ties. */
            if (index < TRACKED_TRIANGLES) {
                const uint32_t bit = 1u << (index % 32u);
                uint32_t *word = &tested[index / 32u];
                if (*word & bit) continue;
                *word |= bit;
            }
            if (!valid_vector(tri) || !valid_vector(tri + 3) || !valid_vector(tri + 6)) {
                c->invalid = 1;
                return;
            }
            cast_triangle(c, tri, index);
            continue;
        }
        t = ray_triangle(c->start, c->dir, tri);
        if (t >= 0.0f && t <= c->best && face_normal(n, tri, c->dir))
            contact(c, t, n, P2E_QUERY_STATIC, index);
    }
}

/* Clip the distance interval to a closed slab. A parallel ray on its
 * boundary is in both slabs. No infinite reciprocals on the EE. */
static int clip(float p, float d, float lo, float hi, float *enter, float *leave)
{
    float a, b;
    if (fabsf(d) < 1e-20f) return p >= lo && p <= hi;
    a = ((d > 0.0f ? lo : hi) - p) / d;
    b = ((d > 0.0f ? hi : lo) - p) / d;
    if (a > *enter) *enter = a;
    if (b < *leave) *leave = b;
    return *enter <= *leave;
}

static int cell_at(float x, uint32_t count)
{
    return (int)p2e_clamp(x, 0.0f, (float)(count - 1u));
}

/* Walk the supercover one z row at a time. Each row contains one x span.
 * The total horizontal distance is at most the grid width, with constant
 * extra cells per row for closed boundaries (four cells at a corner).
 * The roundoff margin is in cells, below the cooker's 0.01 padding.
 * Sweeps expand the slabs and spans by the radius, at most the whole grid. */
static void walk_grid(Cast *c, const Grid *g)
{
    const P2eCollisionHeader *h = g->header;
    const float inv = 1.0f / h->cell_size;
    const float x = (c->start[0] - h->origin[0]) * inv, z = (c->start[2] - h->origin[1]) * inv;
    const float dx = c->dir[0] * inv, dz = c->dir[2] * inv;
    const float pad = 0.0001f + c->radius * inv;
    float enter = 0.0f, leave = c->best;
    uint32_t tested[TRIANGLE_WORDS] = {0};
    int row, last;
    if (!clip(x, dx, -pad, (float)h->columns + pad, &enter, &leave) ||
        !clip(z, dz, -pad, (float)h->rows + pad, &enter, &leave)) return;
    row = cell_at(z + dz * (dz < 0.0f ? leave : enter) - pad, h->rows);
    last = cell_at(z + dz * (dz < 0.0f ? enter : leave) + pad, h->rows);
    for (; row <= last; row++) {
        float a = enter, b = leave;
        int col, end;
        if (!clip(z, dz, (float)row - pad, (float)(row + 1) + pad, &a, &b)) continue;
        col = cell_at(x + dx * (dx < 0.0f ? b : a) - pad, h->columns);
        end = cell_at(x + dx * (dx < 0.0f ? a : b) + pad, h->columns);
        for (; col <= end; col++) {
            visit_cell(c, g, (uint32_t)row * h->columns + (uint32_t)col, tested);
            if (c->invalid) return;
        }
    }
}

static P2eQueryResult cast(const P2eWorld *w, const float start[3], const float dir[3], float reach,
                           float radius, P2eQueryFilter filter, float *legacy_distance, P2eQueryHit *hit)
{
    const int legacy = legacy_distance != NULL;
    const P2eCollider *boxes = (const P2eCollider *)p2e_section(w->scene, P2E_SEC_COLLIDER);
    Cast c = {start, dir, reach, filter.min_normal_y, radius, hit, legacy, 0, -1.0f, {0}, {0}};
    Grid g;
    uint32_t i;
    memset(hit, 0, sizeof *hit);
    if ((filter.mask & P2E_QUERY_STATIC) && open_grid(w, &g)) {
        if (!legacy && (!valid_scalar(g.header->origin[0]) || !valid_scalar(g.header->origin[1])))
            return P2E_QUERY_INVALID;
        walk_grid(&c, &g);
        if (c.invalid) return P2E_QUERY_INVALID;
    }
    if (filter.mask & P2E_QUERY_BOX) {
        for (i = 0; i < p2e_count(w->scene, P2E_SEC_COLLIDER); i++) {
            float lo[3], hi[3], n[3], t;
            if (!collider_box(w, &boxes[i], lo, hi)) continue;
            if (!legacy && (!valid_vector(lo) || !valid_vector(hi))) return P2E_QUERY_INVALID;
            hit->candidates++;
            if (radius > 0.0f) {
                sweep_box(&c, lo, hi, boxes[i].entity);
                continue;
            }
            t = ray_box(start, dir, c.best, lo, hi, 0.0f, legacy, n);
            if (t >= 0.0f) contact(&c, t, n, P2E_QUERY_BOX, boxes[i].entity);
        }
    }
    if (!hit->type) return P2E_QUERY_MISS;
    if (legacy) *legacy_distance = c.best;
    else if (reach > 0.0f) hit->fraction = c.best / reach;
    return P2E_QUERY_HIT;
}

static P2eQueryResult query(const P2eWorld *w, const float start[3], const float vector[3], float reach,
                            float radius, P2eQueryFilter filter, P2eQueryHit *hit)
{
    float d[3], largest = 0.0f;
    int k;
    if (!w || !w->scene || !hit || !valid_vector(start) || !valid_vector(vector) ||
        (filter.mask & ~P2E_QUERY_ALL) || !valid_scalar(filter.min_normal_y) ||
        filter.min_normal_y < -1.0f || filter.min_normal_y > 1.0f) return P2E_QUERY_INVALID;
    for (k = 0; k < 3; k++)
        if (fabsf(vector[k]) > largest) largest = fabsf(vector[k]);
    if (largest < P2E_QUERY_MIN && (largest != 0.0f || radius == 0.0f)) return P2E_QUERY_INVALID;
    /* Segments and sweeps use their original displacement over [0,1].
     * Only a ray has a physical reach independent of its direction. */
    if (reach < 0.0f) return cast(w, start, vector, 1.0f, radius, filter, NULL, hit);
    {
        const float length = sqrtf(dot(vector, vector));
        for (k = 0; k < 3; k++) d[k] = vector[k] / length;
    }
    return cast(w, start, d, reach, radius, filter, NULL, hit);
}

P2eQueryResult p2e_query_ray(const P2eWorld *w, const float start[3], const float direction[3],
                             float reach, P2eQueryFilter filter, P2eQueryHit *hit)
{
    if (!valid_scalar(reach) || (reach != 0.0f && reach < P2E_QUERY_MIN)) return P2E_QUERY_INVALID;
    return query(w, start, direction, reach, 0.0f, filter, hit);
}

P2eQueryResult p2e_query_segment(const P2eWorld *w, const float start[3], const float end[3],
                                 P2eQueryFilter filter, P2eQueryHit *hit)
{
    float delta[3];
    if (!valid_vector(start) || !valid_vector(end)) return P2E_QUERY_INVALID;
    sub(delta, end, start);
    return query(w, start, delta, -1.0f, 0.0f, filter, hit);
}

P2eQueryResult p2e_query_sphere(const P2eWorld *w, const float start[3], const float displacement[3],
                                float radius, uint32_t mask, P2eQueryHit *hit)
{
    const P2eQueryFilter filter = {mask, -1.0f};
    if (!valid_scalar(radius) || radius < P2E_QUERY_MIN) return P2E_QUERY_INVALID;
    return query(w, start, displacement, -1.0f, radius, filter, hit);
}

/* --- Hitscan -------------------------------------------------------------- */

/* A moving or trigger box against the shot so far, `target` being the entity
 * shot if it is one. On a tie a target wins, then the lower entity. */
static int shot_box(Cast *c, const float lo[3], const float hi[3], uint32_t entity, int alive, uint32_t *target)
{
    float n[3], t;
    if (!valid_vector(lo) || !valid_vector(hi)) return 0;
    t = ray_box(c->start, c->dir, c->best, lo, hi, 0.0f, 0, n);
    if (t < 0.0f) return 1;
    if (t == c->best && c->hit->type) {
        if (*target != P2E_NONE ? !alive || entity >= *target : !alive && entity >= c->hit->index) return 1;
    }
    c->best = t;
    c->hit->type = P2E_QUERY_BOX;
    c->hit->index = entity;
    memcpy(c->hit->normal, n, sizeof c->hit->normal);
    *target = alive ? entity : P2E_NONE;
    return 1;
}

uint32_t p2e_shot_boxes(const P2eWorld *w)
{
    return p2e_count(w->scene, P2E_SEC_COLLIDER) + p2e_count(w->scene, P2E_SEC_TRIGGER);
}

int p2e_shot_box(const P2eWorld *w, uint32_t box, float lo[3], float hi[3], uint32_t *entity)
{
    const P2eCollider *colliders = (const P2eCollider *)p2e_section(w->scene, P2E_SEC_COLLIDER);
    const P2eTrigger *triggers = (const P2eTrigger *)p2e_section(w->scene, P2E_SEC_TRIGGER);
    const uint32_t first = p2e_count(w->scene, P2E_SEC_COLLIDER);
    int k;
    if (box >= p2e_shot_boxes(w)) return 0;
    if (box < first) {
        *entity = colliders[box].entity;
        return collider_box(w, &colliders[box], lo, hi) && p2e_enabled(w, *entity);
    }
    *entity = triggers[box - first].entity;
    if (!p2e_health(w, *entity) || !w->visible[*entity] || !p2e_enabled(w, *entity)) return 0;
    for (k = 0; k < 3; k++) {
        lo[k] = w->matrices[*entity].m[12 + k] - triggers[box - first].half[k];
        hi[k] = w->matrices[*entity].m[12 + k] + triggers[box - first].half[k];
    }
    return 1;
}

P2eQueryResult p2e_hitscan(const P2eWorld *w, const float start[3], const float direction[3], float reach,
                           uint32_t ignore, P2eShot *shot)
{
    return p2e_hitscan_posed(w, start, direction, reach, ignore, NULL, NULL, shot);
}

P2eQueryResult p2e_hitscan_posed(const P2eWorld *w, const float start[3], const float direction[3], float reach,
                                 uint32_t ignore, P2eShotPose pose, void *context, P2eShot *shot)
{
    float dir[3], length, largest = 0.0f;
    uint32_t i, target = P2E_NONE;
    P2eQueryHit hit;
    Grid g;
    int k;
    if (shot) {
        memset(shot, 0, sizeof *shot);
        shot->target = P2E_NONE;
    }
    if (!w || !w->scene || !shot || !valid_vector(start) || !valid_vector(direction) || !valid_scalar(reach) ||
        (reach != 0.0f && reach < P2E_QUERY_MIN)) return P2E_QUERY_INVALID;
    for (k = 0; k < 3; k++)
        if (fabsf(direction[k]) > largest) largest = fabsf(direction[k]);
    if (largest < P2E_QUERY_MIN) return P2E_QUERY_INVALID;
    length = sqrtf(dot(direction, direction));
    for (k = 0; k < 3; k++) dir[k] = direction[k] / length;
    memset(&hit, 0, sizeof hit);
    {
        Cast c = {start, dir, reach, -1.0f, 0.0f, &hit, 0, 0, -1.0f, {0}, {0}};
        /* Boxes first: what they hit shortens the walk through the grid. A box
         * also beats a triangle at the same distance. */
        for (i = 0; i < p2e_shot_boxes(w); i++) {
            float lo[3], hi[3], past_lo[3], past_hi[3];
            uint32_t entity = P2E_NONE;
            const int now = p2e_shot_box(w, i, lo, hi, &entity);
            const int trigger = i >= p2e_count(w->scene, P2E_SEC_COLLIDER);
            int alive, then = now;
            if (entity == ignore || entity == P2E_NONE) continue;
            alive = trigger || p2e_health(w, entity) != 0;
            if (pose) {
                if (now) {
                    memcpy(past_lo, lo, sizeof lo);
                    memcpy(past_hi, hi, sizeof hi);
                }
                then = pose(context, i, entity, past_lo, past_hi, now);
                if (then && !shot_box(&c, past_lo, past_hi, entity, alive, &target)) return P2E_QUERY_INVALID;
                /* What nobody can shoot also blocks where it is now. */
                if (now && !alive && !shot_box(&c, lo, hi, entity, 0, &target)) return P2E_QUERY_INVALID;
            } else if (now && !shot_box(&c, lo, hi, entity, alive, &target)) {
                return P2E_QUERY_INVALID;
            }
        }
        if (open_grid(w, &g)) {
            if (!valid_scalar(g.header->origin[0]) || !valid_scalar(g.header->origin[1])) return P2E_QUERY_INVALID;
            walk_grid(&c, &g);
            if (c.invalid) return P2E_QUERY_INVALID;
        }
        if (!hit.type) return P2E_QUERY_MISS;
        if (reach > 0.0f) shot->fraction = c.best / reach;
        for (k = 0; k < 3; k++) shot->point[k] = start[k] + dir[k] * c.best;
    }
    memcpy(shot->normal, hit.normal, sizeof shot->normal);
    if (hit.type == P2E_QUERY_BOX) shot->target = target;
    return P2E_QUERY_HIT;
}

float p2e_world_raycast(const P2eWorld *w, const float origin[3], const float direction[3], float reach, float normal[3])
{
    const P2eQueryFilter all = {P2E_QUERY_ALL, -1.0f};
    P2eQueryHit hit;
    float t;
    if (cast(w, origin, direction, reach, 0.0f, all, &t, &hit) != P2E_QUERY_HIT) return -1.0f;
    if (normal) memcpy(normal, hit.normal, sizeof hit.normal);
    return t;
}
