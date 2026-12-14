#ifndef PS2_VU_H
#define PS2_VU_H

#include "p2e/runtime.h"

// Set P2E_EE_ONLY in the PS2Build target to disable the VU1 path.
const char *vu_init(const P2ePak *pak);
int vu_inside(uint32_t mesh, const P2eMat4 *mvp);
const char *vu_batch(const P2eMat4 *mvp, const float *position, const float *uv,
                     unsigned count, uint32_t tint);
#endif
