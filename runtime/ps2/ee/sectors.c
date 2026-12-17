// Contract C20. The world decides which sectors are wanted (common/src/sector.c);
// this file brings their data. One sector is read at a time, in the parts
// loader_read makes, by a thread above the main thread: it runs as soon as a
// read completes and sleeps the rest of the time, so frames go on. The checks of
// what arrived sleep between slices for the same reason.
//
// The thread never prints: newlib's stdout is the main thread's. The main thread
// does not print either while a read is in flight, because stdout and the read
// share the SDK's file lock; its lines wait here.
#include "sectors.h"

#if P2E_FEATURE_SECTORS
#include "audio.h"
#include "loader.h"
#include "renderer.h"

#include <stdarg.h>
#include <stdio.h>
#include <kernel.h>
#include <delaythread.h>
#include <timer.h>

enum {
    LOAD_TRIES = 3, // whole reads of a sector; each part of one is retried too
    LOADER_PRIORITY = 63, MAIN_PRIORITY = P2E_MAIN_PRIORITY,
    PACE_US = 2000,  // sleep after each slice of the checks
    LATE_US = 25000, // a frame and a half
    LINES = 8, LINE_BYTES = 128
};

typedef struct {
    uint32_t sector, ticket; // sector P2E_NONE: nothing of it is here
    uint32_t offset, size;   // of its group in the PAK
    int placed;              // the runtime reads it
} Slot;

typedef struct {
    uint32_t sector, slot, bytes;
    u64 start, us;
    unsigned frames, late;
    int active;
} Load;

// What the thread does. Main fills it, wakes the thread and leaves it alone
// until `done` is signalled.
static struct {
    const P2ePak *pak;
    uint32_t scene, sector, offset, bytes;
    unsigned char *to;
    int stream, paced;
    unsigned retries;
    const char *error;
} job;

static unsigned char stack[16 * 1024] ALIGNED(16);
static int thread_id = -1, wake, done, gate = -1;
static Slot slots[P2E_MAX_SECTOR_SLOTS];
static unsigned slot_count, scene_entry_of_slots;
static uint32_t slot_bytes;
static unsigned char *memory;
static int busy_slot = -1;
static Load loading, landed; // the read in flight; one just placed
static u64 last_call;
static char lines[LINES][LINE_BYTES];
static unsigned line_count;

static void say(const char *format, ...)
{
    if (line_count == LINES) return;
    va_list args;
    va_start(args, format);
    vsnprintf(lines[line_count++], LINE_BYTES, format, args);
    va_end(args);
}

static void print_lines(void)
{
    for (unsigned i = 0; i < line_count; ++i) printf("%s\n", lines[i]);
    line_count = 0;
}

int sectors_reading(void) { return busy_slot >= 0; }

size_t sectors_bytes(void) { return (size_t)slot_count * slot_bytes; }

void sectors_device(int lock)
{
    if (gate < 0) return;
    if (lock) WaitSema(gate);
    else SignalSema(gate);
}

// Around every use of the device by the thread.
static void reader_lock(int lock)
{
#if P2E_FEATURE_MUSIC_STREAM
    static int held;
    if (lock) {
        sectors_device(1);
        held = job.stream && audio_reader_lock(1);
    } else {
        if (held) audio_reader_lock(0);
        held = 0;
        sectors_device(0);
    }
#else
    sectors_device(lock);
#endif
}

static void pace(void *ctx, uint32_t vertices)
{
    (void)ctx, (void)vertices;
    DelayThread(PACE_US);
}

static void reader(void *arg)
{
    (void)arg;
    for (;;) {
        WaitSema(wake);
        job.error = NULL;
        for (unsigned tries = 0; tries < LOAD_TRIES; ++tries) {
            if (tries) ++job.retries;
            // No line of what the slot held may be left in the cache.
            FlushCache(0);
            job.error = loader_read(job.offset, job.to, job.bytes, reader_lock, &job.retries);
            if (job.error) continue;
            FlushCache(0);
            if (p2e_pak_check_sector(job.pak, job.scene, job.sector, job.to, job.paced ? pace : NULL, NULL) == P2E_OK)
                break;
            job.error = "its data is damaged";
        }
        SignalSema(done);
    }
}

static const char *start_thread(void)
{
    extern void *_gp;
    ee_sema_t sema = {.max_count = 1, .init_count = 0};
    wake = CreateSema(&sema);
    done = CreateSema(&sema);
    sema.init_count = 1;
    gate = CreateSema(&sema);
    ee_thread_t thread = {.func = reader, .stack = stack, .stack_size = sizeof stack,
                          .gp_reg = &_gp, .initial_priority = LOADER_PRIORITY};
    thread_id = CreateThread(&thread);
    // The reader must be able to take the processor from a frame that never
    // sleeps, so the main thread goes below it.
    if (wake < 0 || done < 0 || gate < 0 || thread_id < 0 || ChangeThreadPriority(GetThreadId(), MAIN_PRIORITY) < 0 ||
        StartThread(thread_id, NULL) < 0)
        return "Cannot start the sector reader";
    return NULL;
}

static void forget(P2ePak *pak, unsigned i)
{
    Slot *s = &slots[i];
    if (s->placed) {
        const u64 start = GetTimerSystemTime();
        renderer_sector_release(pak, s->offset, s->size);
        p2e_pak_clear_sector(pak, i);
        // Unloading is immediate: no frame goes by.
        say("P2E sector release sector=%u slot=%u bytes=%u us=%u frames=0", (unsigned)s->sector, i, (unsigned)s->size,
            (unsigned)((GetTimerSystemTime() - start) * 1000000 / kBUSCLK));
    }
    s->sector = P2E_NONE;
    s->placed = 0;
}

// Starts reading the next sector a slot waits for, if any.
static void read_next(P2eWorld *world, const P2ePak *pak, int paced)
{
    for (unsigned i = 0; i < slot_count && busy_slot < 0; ++i) {
        uint32_t ticket;
        if (slots[i].sector != P2E_NONE || !p2e_sector_waiting(world, i)) continue;
        const uint32_t sector = p2e_sector_in_slot(world, i, &ticket);
        const P2eSector *r = p2e_sector_record(world, sector);
        if (!r->group_size) continue; // the world loads an empty one itself
        slots[i] = (Slot){sector, ticket, r->group_offset, r->group_size, 0};
        job.pak = pak;
        job.scene = scene_entry_of_slots;
        job.sector = sector;
        job.offset = r->group_offset;
        job.bytes = r->group_size;
        job.to = memory + (size_t)i * slot_bytes;
        job.paced = paced;
        job.retries = 0;
#if P2E_FEATURE_MUSIC_STREAM
        job.stream = audio_streaming();
#endif
        loading = (Load){sector, i, r->group_size, GetTimerSystemTime(), 0, 0, 0, 1};
        busy_slot = (int)i;
        SignalSema(wake);
    }
}

// The read has ended. The world may have let the sector go meanwhile.
static const char *arrived(P2eWorld *world, P2ePak *pak)
{
    const unsigned i = (unsigned)busy_slot;
    Slot *s = &slots[i];
    uint32_t ticket;
    busy_slot = -1;
    loading.active = 0;
    if (s->sector == P2E_NONE || p2e_sector_in_slot(world, i, &ticket) != s->sector || ticket != s->ticket) {
        s->sector = P2E_NONE;
        return NULL;
    }
    if (job.error) {
        say("P2E sector failed sector=%u slot=%u retries=%u: %s", (unsigned)s->sector, i, job.retries, job.error);
        p2e_sector_failed(world, s->sector);
        s->sector = P2E_NONE;
        return NULL;
    }
    FlushCache(0);
    p2e_pak_place_sector(pak, scene_entry_of_slots, s->sector, i, job.to);
    s->placed = 1;
    const char *error = renderer_sector_upload(pak, p2e_sector_record(world, s->sector), i);
    if (error) return error;
    p2e_sector_loaded(world, s->sector);
    loading.us = (GetTimerSystemTime() - loading.start) * 1000000 / kBUSCLK;
    landed = loading;
    landed.active = 1;
    return NULL;
}

static void report_landed(void)
{
    if (!landed.active) return;
    landed.active = 0;
    say("P2E sector load sector=%u slot=%u bytes=%u us=%u frames=%u late=%u", (unsigned)landed.sector,
        (unsigned)landed.slot, (unsigned)landed.bytes, (unsigned)landed.us, landed.frames, landed.late);
}

const char *sectors_begin(P2eWorld *world, P2ePak *pak, uint32_t scene_entry)
{
    static char message[160];
    const unsigned count = p2e_sector_slots(world);
    slot_count = 0;
    slot_bytes = 0;
    if (!count) return NULL;
    if (thread_id < 0) {
        const char *error = start_thread();
        if (error) return error;
    }
    uint32_t largest = 0;
    for (uint32_t i = 0; i < p2e_sector_count(world); ++i)
        if (p2e_sector_record(world, i)->group_size > largest) largest = p2e_sector_record(world, i)->group_size;
    largest = (largest + 63u) & ~63u;
    size_t free_bytes;
    memory = loader_tail(&free_bytes);
    if ((uint64_t)largest * count > free_bytes) {
        snprintf(message, sizeof message, "Scene %u does not fit: %u sector slots of %u KiB, %u KiB are free",
                 (unsigned)scene_entry, count, (unsigned)(largest / 1024), (unsigned)(free_bytes / 1024));
        return message;
    }
    slot_count = count;
    slot_bytes = largest;
    scene_entry_of_slots = scene_entry;
    for (unsigned i = 0; i < P2E_MAX_SECTOR_SLOTS; ++i) slots[i] = (Slot){P2E_NONE, 0, 0, 0, 0};
    printf("P2E sectors scene=%u count=%u slots=%u slot_bytes=%u\n", (unsigned)scene_entry,
           (unsigned)p2e_sector_count(world), count, (unsigned)largest);
    // What the start view holds is there before the first frame.
    for (;;) {
        read_next(world, pak, 0);
        if (busy_slot < 0) break;
        WaitSema(done);
        const char *error = arrived(world, pak);
        if (error) return error;
        report_landed();
        print_lines();
    }
    print_lines();
    last_call = GetTimerSystemTime();
    return NULL;
}

void sectors_end(P2ePak *pak)
{
    if (busy_slot >= 0) {
        WaitSema(done);
        busy_slot = -1;
    }
    loading.active = 0;
    report_landed();
    for (unsigned i = 0; i < slot_count; ++i) forget(pak, i);
    slot_count = 0;
    slot_bytes = 0;
    print_lines();
}

const char *sectors_update(P2eWorld *world, P2ePak *pak)
{
    if (!slot_count) return NULL;
    const u64 now = GetTimerSystemTime();
    const int late = (now - last_call) * 1000000 / kBUSCLK > LATE_US;
    last_call = now;
    // The frame after a sector was placed carries its upload, so it counts too.
    if (landed.active) {
        landed.late += (unsigned)late;
        report_landed();
    }
    if (loading.active) {
        ++loading.frames;
        loading.late += (unsigned)late;
    }
    for (unsigned i = 0; i < slot_count; ++i) {
        uint32_t ticket;
        if (slots[i].sector != P2E_NONE &&
            (p2e_sector_in_slot(world, i, &ticket) != slots[i].sector || ticket != slots[i].ticket)) {
            // The thread may still be writing there: arrived() frees it then.
            if ((int)i != busy_slot) forget(pak, i);
        }
    }
    if (busy_slot >= 0 && PollSema(done) >= 0) {
        const char *error = arrived(world, pak);
        if (error) return error;
    }
    read_next(world, pak, 1);
    if (busy_slot < 0) print_lines();
    return NULL;
}
#endif
