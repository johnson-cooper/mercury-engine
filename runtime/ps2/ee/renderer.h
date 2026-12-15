#ifndef PS2_RENDERER_H
#define PS2_RENDERER_H

#include "p2e/runtime.h"
#ifndef P2E_PROFILE
#define P2E_PROFILE 1
#endif

typedef struct {
    unsigned textures_bytes, triangles, clipped, sprites, vu_batches;
    unsigned gif_qw, tex_binds, batches;
#if P2E_PROFILE
    unsigned submitted_batches, culled, chain_qw, upload_bytes, clut_bytes;
    int uncertain_counts;
    uint64_t vif_ticks;
#endif
    uint64_t finish_ticks, vsync_ticks;
} RenderStats;

// Single GS owner. The immutable PAK must stay resident until shutdown.
// A non-null return string is a terminal error for the caller to display.
const char *renderer_init(void);
enum { WARNING_SILENT, WARNING_SAVE, WARNING_LOAD };
void renderer_warning(unsigned kind);
// Between frames, once the scene's group is loaded: put its textures in GS
// memory in place of the previous scene's, and check its meshes.
const char *renderer_scene(const P2ePak *pak, uint32_t scene_entry);
const char *renderer_frame(const P2eWorld *world, RenderStats *stats);

#endif
