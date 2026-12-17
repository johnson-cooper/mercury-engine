// Streamed music. The IOP reads the file itself and feeds the SPU2, so the EE
// is not on the path: a frame, a scene group load or a memory card save cannot
// stall the music.
//
//   reader thread: file -> STREAM_SLOTS slots in IOP memory
//   voice thread:  slot -> the half of the SPU2 ring that voice 0 has left
#include "irx_imports.h"
#include "stream.h"

enum { CORE = 1, MUSIC = 0, DMA = 1, BLOCKS = STREAM_HALF / 16, SPU_CLOCK = 36864000,
       READ_TRIES = 50 }; // in a row, 100 ms apart, before the music is given up

static unsigned char slots[STREAM_SLOTS][STREAM_HALF] __attribute__((aligned(64)));
static unsigned char silence[STREAM_HALF] __attribute__((aligned(64)));
static unsigned wraps[STREAM_SLOTS];

// `state` guards everything below, `device` is held around every file call.
static int state, device, voice_id, reader_id;
static volatile int startup;
static StreamRequest request;
static unsigned generation, produced, consumed;
static int playing;
static unsigned current, half_wraps[2], half_ticks, switched;
static AudioStatus counters;

static unsigned now(void)
{
    iop_sys_clock_t clock;
    GetSystemTime(&clock);
    return clock.lo;
}

// The cooked flags loop the whole sample; in the ring only its two ends do.
static int write_half(unsigned half, unsigned char *data)
{
    for (unsigned i = 0; i < BLOCKS; ++i) data[i * 16 + 1] = 2;
    if (half == 0) data[1] = 6;                        // loop start
    else data[(BLOCKS - 1) * 16 + 1] = 3;              // end: jump back to it
    unsigned address = STREAM_SPU + half * STREAM_HALF;
    if (sceSdVoiceTrans(DMA, SD_TRANS_WRITE, data, (u32 *)address, STREAM_HALF) != STREAM_HALF)
        return 0;
    for (int i = 0; i < 1000; ++i) {
        if (sceSdVoiceTransStatus(DMA, 0)) return 1;
        DelayThread(100);
    }
    return 0;
}

static void fill(unsigned half)
{
    half_wraps[half] = 0;
    if (produced != consumed) {
        unsigned slot = consumed % STREAM_SLOTS;
        if (write_half(half, slots[slot])) half_wraps[half] = wraps[slot];
        else ++counters.underruns;
        ++consumed; // the reader may overwrite it from here on
    } else {
        ++counters.underruns;
        write_half(half, silence);
    }
}

static void step(void)
{
    if (!request.size) return;
    unsigned voice = SD_VOICE(CORE, MUSIC);
    if (!playing) {
        if (produced - consumed < 2) return;
        fill(0);
        fill(1);
        sceSdSetAddr(voice | SD_VADDR_SSA, STREAM_SPU);
        sceSdSetParam(voice | SD_VPARAM_PITCH, request.pitch);
        sceSdSetSwitch(CORE | SD_SWITCH_KON, 1u << MUSIC);
        playing = 1;
        current = 0;
        switched = now();
        return;
    }
    unsigned at = sceSdGetAddr(voice | SD_VADDR_NAX) - STREAM_SPU;
    if (at >= 2 * STREAM_HALF) return;
    unsigned half = at / STREAM_HALF, time = now();
    if (half == current) {
        // A whole lap went unnoticed: the ring replayed old data.
        if (time - switched > 2 * half_ticks) {
            ++counters.underruns;
            switched = time;
        }
        return;
    }
    counters.played += STREAM_HALF;
    counters.loops += half_wraps[current];
    fill(current);
    current = half;
    switched = time;
}

// Do not touch either semaphore until all three threads have started.
// On failure let running workers delete themselves at a known safe point.
static void await_startup(void)
{
    while (!startup) DelayThread(1000);
    if (startup < 0) ExitDeleteThread();
}

static void voice_thread(void *arg)
{
    (void)arg;
    await_startup();
    for (;;) {
        DelayThread(5000); // a half lasts at least 0.29 s
        WaitSema(state);
        step();
        SignalSema(state);
    }
}

static void count_handle(unsigned *counter)
{
    WaitSema(state);
    ++*counter;
    SignalSema(state);
}

static void reader_thread(void *arg)
{
    (void)arg;
    await_startup();
    static StreamRequest mine;
    unsigned serving = 0, position = 0, failures = 0;
    int fd = -1;
    for (;;) {
        WaitSema(state);
        int changed = serving != generation;
        if (changed) {
            serving = generation;
            mine = request;
        }
        int full = produced - consumed == STREAM_SLOTS;
        unsigned slot = produced % STREAM_SLOTS;
        SignalSema(state);
        if (changed) {
            position = 0;
            failures = 0;
            if (fd >= 0) {
                WaitSema(device);
                if (close(fd) >= 0) count_handle(&counters.closes);
                SignalSema(device);
                fd = -1;
            }
        }
        if (!mine.size || full || failures == READ_TRIES) {
            DelayThread(10000);
            continue;
        }

        unsigned filled = 0, ends = 0, at = position;
        WaitSema(device);
        if (fd < 0) {
            fd = open(mine.path, FIO_O_RDONLY);
            if (fd >= 0) count_handle(&counters.opens);
            if (fd >= 0 && lseek(fd, mine.offset + at, 0) != (int)(mine.offset + at)) {
                if (close(fd) >= 0) count_handle(&counters.closes);
                fd = -1;
            }
        }
        while (fd >= 0 && filled < STREAM_HALF) {
            unsigned bytes = STREAM_HALF - filled;
            if (bytes > mine.size - at) bytes = mine.size - at;
            if (read(fd, slots[slot] + filled, bytes) != (int)bytes) break;
            filled += bytes;
            at += bytes;
            if (at == mine.size) {
                at = 0;
                ++ends;
                if (lseek(fd, mine.offset, 0) != (int)mine.offset) break;
            }
        }
        if (filled != STREAM_HALF && fd >= 0) {
            if (close(fd) >= 0) count_handle(&counters.closes); // reopened on the next attempt
            fd = -1;
        }
        SignalSema(device);

        if (filled != STREAM_HALF) {
            ++failures;
            WaitSema(state);
            ++counters.read_errors;
            SignalSema(state);
            DelayThread(100000);
            continue;
        }
        failures = 0;
        WaitSema(state);
        if (serving == generation) {
            wraps[slot] = ends;
            position = at;
            ++produced;
        }
        SignalSema(state);
    }
}

void stream_set(const StreamRequest *next)
{
    WaitSema(state);
    request = *next;
    request.path[STREAM_PATH - 1] = 0;
    ++generation;
    produced = consumed = 0;
    playing = 0;
    if (request.size) {
        // Silence the old music now; the voice thread keys on once both
        // halves have been read.
        sceSdSetSwitch(CORE | SD_SWITCH_KOFF, 1u << MUSIC);
        // The new music may start faded: its level is here before its key-on.
        sceSdSetParam(SD_VOICE(CORE, MUSIC) | SD_VPARAM_VOLL, request.volume & 0xFFFF);
        sceSdSetParam(SD_VOICE(CORE, MUSIC) | SD_VPARAM_VOLR, request.volume >> 16);
        ++counters.starts;
        // Samples in a half, times system clock ticks per sample.
        half_ticks = BLOCKS * 28 * (SPU_CLOCK / (request.pitch * 48000u / 4096u + 1));
    }
    SignalSema(state);
}

void stream_lock(int lock)
{
    if (lock) WaitSema(device);
    else SignalSema(device);
}

void stream_status(AudioStatus *status)
{
    WaitSema(state);
    *status = counters;
    SignalSema(state);
}

static int semaphore(void)
{
    static iop_sema_t sema = {0, 0, 1, 1};
    return CreateSema(&sema);
}

int stream_init(void)
{
    // Voice above the RPC thread so effects cannot delay a refill. The reader
    // is below every server: a disc read does not give up the processor while
    // the drive works, and the ROM's file server, at 96, carries out the EE's
    // file calls and printed lines. Above it, a read that had to seek held a
    // frame for as long as the seek took (M-052). Eight slots are seconds of
    // music, so the reader can wait its turn.
    static iop_thread_t voice = {TH_C, 0, voice_thread, 2048, 22};
    static iop_thread_t reader = {TH_C, 0, reader_thread, 8192, 120};
    state = semaphore();
    device = semaphore();
    voice_id = CreateThread(&voice);
    reader_id = CreateThread(&reader);
    if (state <= 0 || device <= 0 || voice_id <= 0 || reader_id <= 0) return 0;
    if (StartThread(voice_id, NULL) < 0) return 0;
    voice_id = 0; // no longer dormant
    if (StartThread(reader_id, NULL) < 0) return 0;
    reader_id = 0;
    return 1;
}

void stream_finish_init(int ok)
{
    startup = ok ? 1 : -1;
    if (ok) return;
    if (reader_id > 0) DeleteThread(reader_id);
    if (voice_id > 0) DeleteThread(voice_id);
    if (state > 0) DeleteSema(state);
    if (device > 0) DeleteSema(device);
}
