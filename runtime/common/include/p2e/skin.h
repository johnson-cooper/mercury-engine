/* Skeletal animation on the CPU (C15), shared by the desktop preview and the
 * PS2, so both compute the same poses and vertices. C99, no heap. Scripts use
 * the calls in p2e/game.h; these are for the runtime's own draw path, the
 * backends and tests. */
#ifndef P2E_SKIN_H
#define P2E_SKIN_H

#include "p2e/runtime.h"

/* A build without the `skinning` feature links none of this. */
#ifndef P2E_FEATURE_SKINNING
#define P2E_FEATURE_SKINNING 1
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_SKIN_PLAYING 1u
#define P2E_SKIN_LOOPING 2u
#define P2E_SKIN_FROM_PLAYING 4u /* the clip being blended from */
#define P2E_SKIN_FROM_LOOPING 8u

/* One skinned instance, in the world arena, in the order of the scene's skin
 * section. It is not saved. */
typedef struct P2eSkinState {
    uint32_t clip;  /* index in the skin */
    float time;     /* seconds into it */
    uint32_t from;  /* the clip being blended from, while blend_left > 0 */
    float from_time;
    float blend_left, blend_length; /* seconds */
    float speed;
    uint32_t flags; /* P2E_SKIN_PLAYING.. */
} P2eSkinState;

/* Everything below takes a validated skin blob, as p2e_pak_blob gives it. */

/* The state an instance has when the scene starts or it is activated. */
void p2e_skin_start(P2eSkinState *s, const P2eSkinInstance *authored);
/* `dt` seconds: clips advance by dt times the speed, a blend by dt. */
void p2e_skin_step(const void *skin, P2eSkinState *s, float dt);
/* The clip with this p2e_hash of its name, or P2E_NONE. */
uint32_t p2e_skin_find(const void *skin, uint32_t name);
/* The joints' matrices in the model's space, times their inverse bind
 * matrices: 3x4, column major. `palette` has P2E_MAX_JOINTS entries. Without
 * clips they are identity. */
void p2e_skin_palette(const void *skin, const P2eSkinState *s, float (*palette)[12]);
/* Every vertex of the skin. All four streams hold 4 floats per vertex: w is 1
 * for positions and 0 for normals, which come out unit length. */
void p2e_skin_vertices(const void *skin, const float (*palette)[12], const float *positions, const float *normals,
                       float *out_positions, float *out_normals);

#ifdef __cplusplus
}
#endif
#endif
