#ifndef P2E_IOP_MEMORY_H
#define P2E_IOP_MEMORY_H

#include "memory.h"

#if P2E_MEMSTATS
typedef struct {
    unsigned total, largest, minimum, frame;
} IopMemory;

// Once after boot. The first sample is taken here.
int probe_start(void);
void probe_update(unsigned frame);
const IopMemory *probe_latest(void);
#endif

#endif
