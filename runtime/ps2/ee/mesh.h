// 3D meshes: per-instance state, batch culling against the cooked spheres, and
// either VU1 batches or, with P2E_EE_ONLY, the same arithmetic on the EE.
#ifndef PS2_MESH_H
#define PS2_MESH_H

#include "vu.h"
#include "p2e/runtime.h"

// The GS setup the 3D pass needs from the frame owner.
typedef struct {
    uint64_t zbuf;        // ZBUF_1 with depth writes on
    const uint64_t *tex0; // per asset entry
} MeshTargets;

typedef struct {
    unsigned meshes, batches, culled, inside, clipping;
    unsigned input_triangles, triangles, clipped, tex_binds, direct_qw;
    VuChainStats chain;
    uint64_t build_ticks; // EE time building (and, for EE_ONLY, transforming)
} MeshStats;

const char *mesh_init(const P2ePak *pak);
// Between frames, when a mesh leaves memory: rebuild the lists on next use.
void mesh_forget(void);
void mesh_view(const P2eView *view);
// The first draw of a frame opens the chain; the GIF DMA channel must be idle.
void mesh_draw(const MeshTargets *targets, const P2eMeshDraw *draw);
#if P2E_FEATURE_PARTICLES
// World particles; like mesh_draw, the first of a frame opens the chain.
void mesh_particles(const MeshTargets *targets, const P2eParticleDraw *particles);
#endif
// Closes and waits for the chain, if one is open, and fills `stats`.
const char *mesh_end(MeshStats *stats);
#if P2E_FEATURE_SKINNING
// Room for a skinned mesh's streams until mesh_end, or NULL when the frame's
// vertices are used up.
float *mesh_skin_streams(uint32_t vertices);
#endif

#endif
