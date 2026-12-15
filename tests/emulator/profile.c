// Test-only wrappers. Both builds time the same interval with the same code.
#include "renderer.h"
#include <libpad.h>
#include <delaythread.h>
#include <stdio.h>
#include <timer.h>

static unsigned frame;

int __wrap_padGetState(int port, int slot)
{
    (void)port;
    (void)slot;
    return PAD_STATE_STABLE;
}

unsigned char __wrap_padRead(int port, int slot, struct padButtonStatus *pad)
{
    (void)port;
    (void)slot;
    unsigned buttons = frame >= 370 && frame < 480 ? PAD_SELECT : 0;
    if ((frame >= 375 && frame < 398) || (frame >= 450 && frame < 470)) buttons |= PAD_START;
    *pad = (struct padButtonStatus){.mode = 0x70, .btns = (unsigned short)~buttons,
        .ljoy_h = 128, .ljoy_v = 128, .rjoy_h = 128, .rjoy_v = 128};
    return 8;
}

const char *__real_renderer_frame(const P2eWorld *world, RenderStats *stats);
const char *__wrap_renderer_frame(const P2eWorld *world, RenderStats *stats)
{
    static u64 previous, total;
    // After the timed sample, force one late flip and discard excess ticks.
    if (frame == 365) DelayThread(120000);
    const char *error = __real_renderer_frame(world, stats);
    u64 end = GetTimerSystemTime();
    if (frame > 60 && frame <= 360) total += end - previous - stats->vsync_ticks;
    if (frame == 360)
        printf("P2E cost frames=300 work_ns=%u\n", (unsigned)(total * 10000000 / (3 * kBUSCLK)));
    previous = end;
    ++frame;
    return error;
}
