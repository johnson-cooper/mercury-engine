#ifndef PS2_MEMORY_H
#define PS2_MEMORY_H

#include <stddef.h>

// Cheap EE memory accounting. Define P2E_MEMSTATS=0 to compile it out.
#ifndef P2E_MEMSTATS
#define P2E_MEMSTATS 1
#endif

typedef struct {
    size_t pak, pak_capacity, arena, arena_capacity;
} MemoryBuffers;

#if P2E_MEMSTATS
// First call of main: paint the unused part of the main thread's stack.
void memory_init(void);
int memory_stack_known(void);
// Sample high-water marks and print one "P2E mem" line. A non-null return
// means a budget was exceeded and is a terminal error.
const char *memory_report(const MemoryBuffers *buffers);
#else
static inline void memory_init(void) {}
static inline const char *memory_report(const MemoryBuffers *buffers)
{
    (void)buffers;
    return NULL;
}
#endif

#endif
