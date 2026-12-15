#include "memory.h"

#if P2E_MEMSTATS
#include "profile.h"
#include "probe.h"

#include <stdint.h>
#include <stdio.h>
#include <kernel.h>
#include <timer.h>

// Budgets fail while there is still room to show why. The hard heap limit is
// _heap_size in ps2.yaml; the SDK only needs a few KiB of it today.
enum {
    HEAP_BUDGET = 256 * 1024,
    STACK_MARGIN = 8 * 1024,
    PAINT_GAP = 512, // left unpainted below the caller's frame
};
#define PAINT 0xa5c3a5c3a5c3a5c3ull

extern char _ftext, _fdata, _fbss, _end;
extern void *_sbrk(size_t increment);

static const uint64_t *stack_base;
static size_t stack_size, heap_high;

__attribute__((noinline)) void memory_init(void)
{
    ee_thread_status_t status;
    if (ReferThreadStatus(GetThreadId(), &status) < 0 || !status.stack || status.stack_size <= 0)
        return;
    uintptr_t base = (uintptr_t)status.stack;
    uintptr_t top = (uintptr_t)__builtin_frame_address(0) - PAINT_GAP;
    if (top <= base || top - base > (size_t)status.stack_size) return;
    for (volatile uint64_t *p = (uint64_t *)base; (uintptr_t)p + 8 <= top; ++p) *p = PAINT;
    stack_base = (const uint64_t *)base;
    stack_size = status.stack_size;
}

int memory_stack_known(void)
{
    return stack_base != NULL;
}

// Lowest address ever written, found as the first word that lost its paint.
static size_t stack_free(void)
{
    const uint64_t *p = stack_base, *end = stack_base + stack_size / 8;
    while (p < end && *p == PAINT) ++p;
    return (size_t)(p - stack_base) * 8;
}

const char *memory_report(const MemoryBuffers *buffers)
{
    u64 start = GetTimerSystemTime();
    size_t heap = (uintptr_t)_sbrk(0) - (uintptr_t)&_end;
    size_t heap_limit = (uintptr_t)EndOfHeap() - (uintptr_t)&_end;
    if (heap > heap_high) heap_high = heap;
    size_t free_stack = stack_base ? stack_free() : 0;
    unsigned scan_us = (unsigned)((GetTimerSystemTime() - start) * 1000000 / kBUSCLK);
    const IopMemory *sample = probe_latest();
    char iop[128] = "";
    if (sample)
        snprintf(iop, sizeof iop, " iop_free_bytes=%u iop_min_free_bytes=%u "
                 "iop_largest_bytes=%u iop_sample_frame=%u", sample->total,
                 sample->minimum, sample->largest, sample->frame);
    // stack_used=0/0 means the kernel did not describe the stack: unknown.
    profile_log(PROFILE_MEM, "P2E mem image=%u text=%u data=%u bss=%u heap=%u heap_high=%u/%u "
           "stack_used=%u/%u arena=%u/%u pak=%u/%u scan_us=%u%s\n",
           (unsigned)(&_end - &_ftext), (unsigned)(&_fdata - &_ftext),
           (unsigned)(&_fbss - &_fdata), (unsigned)(&_end - &_fbss),
           (unsigned)heap, (unsigned)heap_high, (unsigned)heap_limit,
           (unsigned)(stack_size - free_stack), (unsigned)stack_size,
           (unsigned)buffers->arena, (unsigned)buffers->arena_capacity,
           (unsigned)buffers->pak, (unsigned)buffers->pak_capacity, scan_us, iop);
    if (heap_high > HEAP_BUDGET) return "EE heap budget exceeded";
    if (stack_base && free_stack < STACK_MARGIN) return "EE stack budget exceeded";
    return NULL;
}

#else
typedef int memory_stats_disabled; // ISO C forbids an empty translation unit
#endif
