// Test settings of sectors.mjs. Never part of a game: sectors.mjs copies this
// file into its staged runtime and puts the functions in place with the linker's
// --wrap, only when asked to.
//   P2E_TEST_MUSIC_DELAY_US  holds the first frame back after the music starts,
//                            which moves the music's reads against the loads
//   P2E_TEST_STALL_TRACE     times on the EE what a frame can wait for. It prints
//                            the calls around each late frame and, near the end
//                            of the path, the main thread's calls of over 3 ms.
//                            at_us is the EE timer in microseconds.
#include "audio.h"
#include "memory.h"
#include "probe.h"
#include "renderer.h"
#include "profile.h"
#include "sectors.h"

#include <kernel.h>
#include <delaythread.h>
#include <sifrpc.h>
#include <timer.h>
#include <stdio.h>
#include <string.h>

#if defined(P2E_TEST_MUSIC_DELAY_US) || defined(P2E_TEST_STALL_TRACE)
#ifndef P2E_TEST_MUSIC_DELAY_US
#define P2E_TEST_MUSIC_DELAY_US 0
#endif
void __real_audio_scene(const P2eWorld *world);
void __wrap_audio_scene(const P2eWorld *world);
void __wrap_audio_scene(const P2eWorld *world)
{
    static int delayed;
    __real_audio_scene(world);
#ifdef P2E_TEST_STALL_TRACE
    if (!delayed) printf("P2E trace music_started_us=%u\n", (unsigned)(GetTimerSystemTime() * 1000000 / kBUSCLK));
#endif
    if (!delayed++ && P2E_TEST_MUSIC_DELAY_US) DelayThread(P2E_TEST_MUSIC_DELAY_US);
}
#endif

#ifdef P2E_TEST_STALL_TRACE
// LATE_US is the frame and a half of sectors.c. SUMMARY_FRAME is after the
// path's last load and before sectors.mjs ends the run.
enum { EVENTS = 2048, SLOW = 64, SLOW_US = 3000, LATE_US = 25000, SUMMARY_FRAME = 1470 };
typedef struct {
    unsigned frame, us;
    int thread;
    u64 start;
    const char *name;
    int arg;
    char text[24];
} Event;
static Event ring[EVENTS], slow[SLOW];
static unsigned head, slows, frame, late;
static u64 last;
static int quiet;

static unsigned micros(u64 ticks) { return (unsigned)(ticks * 1000000 / kBUSCLK); }

static Event *begin(const char *name, int arg, const char *text, int length)
{
    if (quiet) return NULL;
    DI();
    Event *e = &ring[head++ % EVENTS];
    EI();
    e->frame = frame;
    e->thread = GetThreadId();
    e->name = name;
    e->arg = arg;
    e->us = 0;
    int n = 0;
    for (; text && n < length && n < (int)sizeof e->text - 1; ++n) e->text[n] = text[n] < ' ' ? ' ' : text[n];
    e->text[n] = 0;
    e->start = GetTimerSystemTime();
    return e;
}

static void finish(Event *e)
{
    if (!e) return;
    e->us = micros(GetTimerSystemTime() - e->start);
    // Drawing waits for the display and the sector update holds the others.
    if (e->us > SLOW_US && e->frame > 30 && e->thread == 1 && slows < SLOW &&
        strcmp(e->name, "draw") && strcmp(e->name, "sectors"))
        slow[slows++] = *e;
}

static void print(const char *kind, const Event *e)
{
    printf("P2E trace %s=%u at_us=%u us=%u thread=%d %s arg=%d %s\n", kind, e->frame,
           micros(e->start), e->us, e->thread, e->name, e->arg, e->text);
}

// The frames around a late one: every call that took time, in order.
static void dump(void)
{
    quiet = 1;
    printf("P2E trace late_frame=%u\n", late);
    for (unsigned i = head > EVENTS ? head - EVENTS : 0; i < head; ++i) {
        const Event *e = &ring[i % EVENTS];
        if (e->frame + 1 >= late && e->frame <= late) print("frame", e);
    }
    printf("P2E trace end\n");
    quiet = 0;
}

int __real_fioWrite(int fd, const void *ptr, int size);
int __wrap_fioWrite(int fd, const void *ptr, int size);
int __wrap_fioWrite(int fd, const void *ptr, int size)
{
    Event *e = begin("write", size, fd == 1 ? ptr : NULL, size);
    int r = __real_fioWrite(fd, ptr, size);
    finish(e);
    return r;
}

int __real_fioRead(int fd, void *ptr, int size);
int __wrap_fioRead(int fd, void *ptr, int size);
int __wrap_fioRead(int fd, void *ptr, int size)
{
    Event *e = begin("read", size, NULL, 0);
    int r = __real_fioRead(fd, ptr, size);
    finish(e);
    return r;
}

int __real_sceSifCallRpc(SifRpcClientData_t *client, int number, int mode, void *send, int ssize,
                         void *receive, int rsize, SifRpcEndFunc_t end, void *arg);
int __wrap_sceSifCallRpc(SifRpcClientData_t *client, int number, int mode, void *send, int ssize,
                         void *receive, int rsize, SifRpcEndFunc_t end, void *arg);
int __wrap_sceSifCallRpc(SifRpcClientData_t *client, int number, int mode, void *send, int ssize,
                         void *receive, int rsize, SifRpcEndFunc_t end, void *arg)
{
    Event *e = begin(mode & SIF_RPC_M_NOWAIT ? "rpc-nowait" : "rpc", number, NULL, 0);
    int r = __real_sceSifCallRpc(client, number, mode, send, ssize, receive, rsize, end, arg);
    finish(e);
    return r;
}

const char *__real_sectors_update(P2eWorld *world, P2ePak *pak);
const char *__wrap_sectors_update(P2eWorld *world, P2ePak *pak);
const char *__wrap_sectors_update(P2eWorld *world, P2ePak *pak)
{
    static unsigned pending;
    const u64 now = GetTimerSystemTime();
    if (frame > 30 && !pending && micros(now - last) > LATE_US) {
        late = frame;
        pending = 2;
    }
    last = now;
    ++frame;
    if (pending && !--pending) dump();
    if (frame == SUMMARY_FRAME) {
        quiet = 1;
        for (unsigned i = 0; i < slows; ++i) print("slow_frame", &slow[i]);
        quiet = 0;
    }
    Event *e = begin("sectors", sectors_reading(), NULL, 0);
    const char *r = __real_sectors_update(world, pak);
    finish(e);
    return r;
}

#define TIMED(name, call) do { Event *e = begin(name, 0, NULL, 0); call; finish(e); } while (0)

const char *__real_renderer_frame(const P2eWorld *world, RenderStats *stats);
const char *__wrap_renderer_frame(const P2eWorld *world, RenderStats *stats);
const char *__wrap_renderer_frame(const P2eWorld *world, RenderStats *stats)
{
    const char *r;
    TIMED("draw", r = __real_renderer_frame(world, stats));
    return r;
}

#if P2E_MEMSTATS
const char *__real_memory_report(const MemoryBuffers *buffers);
const char *__wrap_memory_report(const MemoryBuffers *buffers);
const char *__wrap_memory_report(const MemoryBuffers *buffers)
{
    const char *r;
    TIMED("memory", r = __real_memory_report(buffers));
    return r;
}

void __real_probe_update(unsigned frame_number);
void __wrap_probe_update(unsigned frame_number);
void __wrap_probe_update(unsigned frame_number) { TIMED("probe", __real_probe_update(frame_number)); }
#endif

void __real_audio_update(P2eWorld *world);
void __wrap_audio_update(P2eWorld *world);
void __wrap_audio_update(P2eWorld *world) { TIMED("audio", __real_audio_update(world)); }
#endif
