#ifndef PS2_RENDERER_H
#define PS2_RENDERER_H

#include "p2e/runtime.h"

typedef struct {
    unsigned textures_bytes, triangles, clipped, sprites, vu_batches;
} RenderStats;

// Single GS owner. The immutable PAK must stay resident until shutdown.
// A non-null return string is a terminal error for the caller to display.
const char *renderer_init(const P2ePak *pak);
const char *renderer_frame(const P2eWorld *world, RenderStats *stats);

#endif
