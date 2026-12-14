/* Portable runtime, shared by the desktop preview and the PS2. C99, no heap,
 * no file I/O: the platform loads bytes and supplies all memory. */
#ifndef P2E_RUNTIME_H
#define P2E_RUNTIME_H

#include <stddef.h>
#include "p2e/format.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum P2eResult {
    P2E_OK = 0,
    P2E_ERR_ALIGNMENT,
    P2E_ERR_FORMAT,   /* bad magic, truncated or inconsistent data */
    P2E_ERR_VERSION,
    P2E_ERR_LIMIT,    /* exceeds a P2E_MAX_* capacity */
    P2E_ERR_MEMORY    /* arena too small */
} P2eResult;

const char *p2e_result_string(P2eResult r);

/* A validated view over a loaded PAK. The bytes must outlive it. */
typedef struct P2ePak {
    const uint8_t *data;
    const P2ePakHeader *header;
    const P2ePakEntry *entries;
} P2ePak;

/* `data` must be P2E_ALIGN aligned. Validates every offset, size and reference;
 * after P2E_OK the accessors below need no further checks. */
P2eResult p2e_pak_open(P2ePak *pak, const void *data, size_t size);
const void *p2e_pak_blob(const P2ePak *pak, uint32_t entry);

/* Row vectors are not used: matrices are column-major, v' = M v,
 * translation in m[12..14]. Right-handed, +Y up, -Z forward. */
typedef struct P2eMat4 { float m[16]; } P2eMat4;

void p2e_mat4_identity(P2eMat4 *out);
void p2e_mat4_mul(P2eMat4 *out, const P2eMat4 *a, const P2eMat4 *b); /* out = a*b; out may alias */
void p2e_mat4_from_trs(P2eMat4 *out, const float t[3], const float q[4], const float s[3]);
int p2e_mat4_inverse_affine(P2eMat4 *out, const P2eMat4 *m);          /* 0 if singular */

/* Pad bits use the DualShock 2 layout, 1 = held. Axes are -1..1, +y down. */
typedef struct P2eInput {
    uint32_t buttons;
    float left_x, left_y, right_x, right_y;
} P2eInput;

typedef struct P2eWorld {
    const P2ePak *pak;
    const P2eSceneHeader *scene;
    P2eEntity *entities;   /* mutable copy */
    P2eMat4 *matrices;     /* world transforms */
    uint8_t *visible;      /* enabled, including all ancestors */
} P2eWorld;

/* Implemented by each platform backend. Frame begin/end, clearing and resource
 * upload belong to the platform, not to this table. */
typedef struct P2eRenderer {
    void *ctx;
    void (*set_camera)(void *ctx, const P2eMat4 *view, float fov_y, float near_z, float far_z);
    void (*draw_mesh)(void *ctx, uint32_t mesh, uint32_t texture, const P2eMat4 *world, const uint8_t color[4]);
    void (*draw_sprite)(void *ctx, const P2eSprite *sprite);
} P2eRenderer;

size_t p2e_world_memory(const P2ePak *pak, uint32_t scene_entry);
/* `arena` must be P2E_ALIGN aligned and at least p2e_world_memory() bytes. */
P2eResult p2e_world_init(P2eWorld *world, const P2ePak *pak, uint32_t scene_entry, void *arena, size_t arena_size);
void p2e_world_update(P2eWorld *world, float dt, const P2eInput *input);
/* Draws meshes through the first visible camera, then sprites in stored order. */
void p2e_world_draw(const P2eWorld *world, const P2eRenderer *renderer);

#ifdef __cplusplus
}
#endif
#endif
