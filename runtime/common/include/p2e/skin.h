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
#define P2E_SKIN_ROOT_LOCKED 16u /* root motion: the pose stays on the entity */
#define P2E_SKIN_FRESH 32u       /* the clip has started and not advanced yet */

/* Clip time is a whole number of these, so that the console and the desktop,
 * whose floats round differently, reach a time in the same step. */
#define P2E_SKIN_TICKS 60000u /* per second */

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
    /* Root motion of the last step: the root joint's movement along the
     * model's x and z, over a blend and round loops. */
    float motion[2];
} P2eSkinState;

/* Everything below takes a validated skin blob, as p2e_pak_blob gives it. */

/* The state an instance has when the scene starts or it is activated. */
void p2e_skin_start(P2eSkinState *s, const P2eSkinInstance *authored);
/* `dt` seconds: clips advance by dt times the speed, a blend by dt, and
 * `motion` is set to the root's movement over it. */
void p2e_skin_step(const void *skin, P2eSkinState *s, float dt);
/* The clip with this p2e_hash of its name, or P2E_NONE. */
uint32_t p2e_skin_find(const void *skin, uint32_t name);
/* The joints' matrices in the model's space, times their inverse bind
 * matrices: 3x4, column major. `palette` has P2E_MAX_JOINTS entries. Without
 * clips they are identity. */
void p2e_skin_palette(const void *skin, const P2eSkinState *s, float (*palette)[12]);
/* One joint's matrix in the model's space in that pose, without the scale the
 * file's joint may have: rotation and translation, 3x4, column major. A NULL
 * state, or a skin without clips, gives the bind pose. A joint the skin does not
 * have gives identity. */
void p2e_skin_joint(const void *skin, const P2eSkinState *s, uint32_t joint, float out[12]);
/* Every vertex of the skin. All four streams hold 4 floats per vertex: w is 1
 * for positions and 0 for normals, which come out unit length. */
void p2e_skin_vertices(const void *skin, const float (*palette)[12], const float *positions, const float *normals,
                       float *out_positions, float *out_normals);

#ifdef __cplusplus
}
#endif
#endif
