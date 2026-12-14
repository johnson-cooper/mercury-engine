// Only crash.mjs links this wrapper. The fault must map back to this file.
#include "p2e/runtime.h"

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __wrap_p2e_world_update(P2eWorld *, float, const P2eInput *);

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    static int updates;
    __real_p2e_world_update(w, dt, pad);
    if (++updates == 90) __asm__ volatile("break 0");
}
