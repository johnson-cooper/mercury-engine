/* Allocation-free 3D queries on an initialized world. */
#ifndef P2E_QUERY_H
#define P2E_QUERY_H

#include "p2e/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_QUERY_STATIC 1u /* two-sided triangle surfaces */
#define P2E_QUERY_BOX 2u    /* enabled moving boxes, world AABB at query time */
#define P2E_QUERY_ALL (P2E_QUERY_STATIC | P2E_QUERY_BOX)

typedef enum P2eQueryResult {
    P2E_QUERY_INVALID = -1,
    P2E_QUERY_MISS = 0,
    P2E_QUERY_HIT = 1
} P2eQueryResult;

typedef struct P2eQueryFilter {
    uint32_t mask;      /* zero selects nothing, unknown bits are invalid */
    float min_normal_y; /* inclusive, -1 disables slope filtering */
} P2eQueryFilter;

typedef struct P2eQueryHit {
    float fraction, normal[3];
    uint32_t type, index; /* P2E_QUERY_STATIC + triangle index or P2E_QUERY_BOX + dense entity */
    uint32_t cells, candidates; /* also on miss, counts repeated triangle references and enabled boxes */
} P2eQueryHit;

/* Single-precision limits for these queries only. All pointers required.
 * The absolute value of each input component (including segment delta),
 * grid origin, visited triangle vertex and enabled world box bound must
 * be <= P2E_QUERY_MAX. Only selected geometry is checked. Out-of-range or
 * nonfinite input returns INVALID. A positive radius or reach and the
 * largest absolute component of a nonzero direction/displacement must
 * be >= P2E_QUERY_MIN. Allow for float resolution at the scene's scale.
 * Zero-area triangles have no surface and are ignored. */
#define P2E_QUERY_MAX 131072.0f
#define P2E_QUERY_MIN 1e-9f

/* min_normal_y in [-1,1]. Both endpoints count. On a tie boxes win,
 * then the lower index. Rays starting inside a box return zero fraction and
 * zero normal. Entry on the boundary gives the face normal. The ray
 * direction is normalized, reach is in metres and may
 * be zero. Coincident segment endpoints are invalid. */
P2eQueryResult p2e_query_ray(const P2eWorld *world, const float start[3], const float direction[3],
                             float reach, P2eQueryFilter filter, P2eQueryHit *hit);
P2eQueryResult p2e_query_segment(const P2eWorld *world, const float start[3], const float end[3],
                                 P2eQueryFilter filter, P2eQueryHit *hit);

/* Positive radius. Sweep the centre by displacement, reporting the first
 * opposing contact. A starting touch or penetration blocks at zero only
 * when moving into it. For a centre exactly on a triangle face, either
 * crossing direction blocks, parallel motion clears. Zero displacement
 * tests overlap including touches. */
P2eQueryResult p2e_query_sphere(const P2eWorld *world, const float start[3], const float displacement[3],
                                float radius, uint32_t mask, P2eQueryHit *hit);

#ifdef __cplusplus
}
#endif
#endif
