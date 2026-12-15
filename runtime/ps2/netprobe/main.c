#include "diagnostic.h"
#include "probe.h"

#include <debug.h>
#include <delaythread.h>
#include <iopcontrol.h>
#include <iopheap.h>
#include <kernel.h>
#include <loadfile.h>
#include <sifrpc.h>
#include <stdint.h>
#include <stdio.h>
#include <timer.h>

void netprobe_step(const char *step)
{
    scr_printf("    %s ...\n", step);
    printf("P2E netprobe step=%s result=BEGIN\n", step);
    fflush(stdout);
}

int netprobe_result(const char *step, int ok, int code)
{
    scr_printf("    %s %s (%d)\n", step, ok ? "PASS" : "FAIL", code);
    printf("P2E netprobe step=%s result=%s code=%d\n", step, ok ? "PASS" : "FAIL", code);
    fflush(stdout);
    return ok;
}

static int reset_iop(void)
{
    SifExitIopHeap();
    SifLoadFileExit();
    sceSifExitRpc();
    const u64 deadline = GetTimerSystemTime() + 5ull * kBUSCLK;
    while (!SifIopReset("", 0)) {
        if (GetTimerSystemTime() >= deadline) return 0;
    }
    while (!SifIopSync()) {
        if (GetTimerSystemTime() >= deadline) return 0;
    }
    sceSifInitRpc(0);
    SifLoadFileInit();
    SifInitIopHeap();
    return 1;
}

int netprobe_sample(const char *step, unsigned serial)
{
    extern char _end;
    extern void *_sbrk(size_t increment);
    if (serial) probe_update(serial);
    const u64 deadline = GetTimerSystemTime() + kBUSCLK;
    const IopMemory *sample;
    do {
        probe_update(0);
        sample = probe_latest();
        if (sample && sample->frame == serial) {
            const uintptr_t heap_end = (uintptr_t)_sbrk(0);
            const uintptr_t heap_base = (uintptr_t)&_end;
            if (heap_end == (uintptr_t)-1 || heap_end < heap_base)
                return netprobe_result("ee-heap", 0, -1);
            const unsigned heap = (unsigned)(heap_end - heap_base);
            scr_printf("    %s IOP %u/%u, EE heap %u\n", step, sample->total, sample->largest, heap);
            printf("P2E netprobe step=%s result=PASS free=%u largest=%u ee_heap=%u\n",
                   step, sample->total, sample->largest, heap);
            fflush(stdout);
            return 1;
        }
        DelayThread(1000);
    } while (GetTimerSystemTime() < deadline);
    return netprobe_result(step, 0, -1);
}

int main(void)
{
    init_scr();
    scr_printf("\n    MERCURY / PS2 ETHERNET DIAGNOSTIC\n\n");
    netprobe_step("reset");
    int ok = netprobe_result("reset", reset_iop(), 0);
    if (ok) {
        netprobe_step("iop-probe");
        ok = probe_start() && netprobe_sample("before", 0);
        if (!ok) netprobe_result("iop-probe", 0, -1);
    }
#ifdef P2E_NET_DIAGNOSTIC
    if (ok) ok = netprobe_run();
#endif
    netprobe_result("summary", ok, ok ? 0 : -1);
    scr_printf("    Photograph the results before resetting.\n");
    for (;;) SleepThread();
}
