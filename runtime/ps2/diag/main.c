// Standalone diagnostic. No save backend, project scripts or report hotkey.
#include "audio.h"
#include "boot.h"
#include "crash.h"
#include "loader.h"
#include "probe.h"
#include "renderer.h"

#include <debug.h>
#include <delaythread.h>
#include <fcntl.h>
#include <graph.h>
#include <gs_privileged.h>
#include <kernel.h>
#include <libmc.h>
#include <libpad.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <timer.h>
#include <unistd.h>

enum { PASS, FAIL, SKIP, UNKNOWN };
enum { DEPENDENCY = 1, NO_CONSENT, NO_MUSIC, BAD_PATH };
static const char *const results[] = {"PASS", "FAIL", "SKIP", "UNKNOWN"};
static unsigned counts[4];
static char rows[11][80];
static unsigned row_count;
static char report[3072];
static size_t used;
static int overflow, pad_open;
static unsigned char pad_area[256] ALIGNED(64), arena[P2E_ARENA_BYTES] ALIGNED(64);
static P2ePak pak;
static P2eWorld world;
static const char *step;

static void screen(void)
{
    init_scr();
    scr_printf("\n\n    MERCURY   /   PS2 DIAGNOSTIC     %s\n\n", crash_build);
}

static void begin(const char *name, const char *detail)
{
    step = name;
    scr_printf("    > %-9s %s\n", step, detail);
    printf("P2E testing %s\n", step);
}

static void append(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void append(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int n = vsnprintf(report + used, sizeof report - used, format, args);
    va_end(args);
    if (n < 0 || (size_t)n >= sizeof report - used) {
        overflow = 1;
        return;
    }
    used += n;
}

static void finish(int result, int code, const char *extra)
{
    size_t start = used;
    ++counts[result];
    if (row_count < sizeof rows / sizeof rows[0]) {
        int n = snprintf(rows[row_count], sizeof rows[0], "%-9s %-7s %d%s", step, results[result], code, extra);
        if (n < 0 || n >= (int)sizeof rows[0]) overflow = 1;
        else ++row_count;
    } else overflow = 1;
    append("P2E diag v=1 step=%s result=%s code=%d%s\n", step, results[result], code, extra);
    if (!overflow) fputs(report + start, stdout);
    scr_printf("      %s  %d%s\n", results[result], code, extra);
}

static void skip(unsigned why)
{
    char field[24];
    snprintf(field, sizeof field, " reason=%u", why);
    finish(SKIP, 0, field);
}

static int buttons(void)
{
    struct padButtonStatus pad;
    if (padGetState(0, 0) != PAD_STATE_STABLE || padRead(0, 0, &pad) < 4) return -1;
    return ~pad.btns & 0xffff;
}

// A held button, reconnect or invalid read cannot authorize a new action.
static int prompt(int yes)
{
    if (!pad_open) return UNKNOWN;
    int released = 0;
    u64 deadline = GetTimerSystemTime() + 8ull * kBUSCLK;
    while (GetTimerSystemTime() < deadline) {
        int b = buttons();
        if (released && b == yes) return PASS;
        if (released && b == PAD_CIRCLE) return FAIL;
        if (released && b == PAD_SQUARE) return UNKNOWN;
        released = b == 0;
        DelayThread(16000);
    }
    return UNKNOWN;
}

static void test_pad(int modules)
{
    begin("pad", "Checking port 1");
    if (!modules) { skip(DEPENDENCY); return; }
    int code = padInit(0);
    if (code != 1) { finish(FAIL, code, " call=1"); return; }
    code = padPortOpen(0, 0, pad_area);
    if (code <= 0) { finish(FAIL, code, " call=2"); return; }
    pad_open = 1;
    u64 deadline = GetTimerSystemTime() + 3ull * kBUSCLK;
    do {
        if (buttons() >= 0) { finish(PASS, 0, " port=1"); return; }
        DelayThread(16000);
    } while (GetTimerSystemTime() < deadline);
    finish(UNKNOWN, 0, " port=1");
}

static void test_timing(void)
{
    begin("timing", "Measuring 60 field intervals");
    int pal = graph_get_region() == GRAPH_MODE_PAL;
    u64 start = 0, end = 0;
    for (int i = 0; i <= 60; ++i) {
        u64 deadline = GetTimerSystemTime() + kBUSCLK;
        *GS_REG_CSR = 8;
        while (!(*GS_REG_CSR & 8)) {
            if (GetTimerSystemTime() >= deadline) { finish(FAIL, 0, " timeout=1"); return; }
        }
        end = GetTimerSystemTime();
        if (!i) start = end;
    }
    unsigned us = (unsigned)((end - start) * 1000000 / (60ull * kBUSCLK));
    char fields[64];
    snprintf(fields, sizeof fields, " pal=%d field_us=%u", pal, us);
    unsigned expected = pal ? 20000 : 16683;
    finish(us >= expected - 1000 && us <= expected + 1000 ? PASS : FAIL, 0, fields);
}

static void test_card(void)
{
    scr_clear();
    scr_setXY(0, 2);
    scr_printf("    MERCURY   /   PS2 DIAGNOSTIC     %s\n\n", crash_build);
    begin("card", "TRIANGLE reads slot 1 info. SQUARE skips.");
    if (prompt(PAD_TRIANGLE) != PASS) { skip(NO_CONSENT); return; }
    scr_printf("      card   /   Loading drivers and reading info\n");
    if (!boot_load_card_modules()) { finish(FAIL, 0, " call=1"); return; }
    int code = mcInit(MC_TYPE_MC);
    if (code < 0) { finish(FAIL, code, " call=2"); return; }
    static int type, available;
    code = mcGetInfo(0, 0, &type, &available, NULL);
    if (code != 0) { finish(FAIL, code, " call=3"); return; }
    int result = 0;
    u64 deadline = GetTimerSystemTime() + 3ull * kBUSCLK;
    while (!(code = mcSync(MC_NOWAIT, NULL, &result)) && GetTimerSystemTime() < deadline)
        DelayThread(10000);
    if (code != 1) { finish(FAIL, code, " call=4"); return; }
    char fields[64];
    snprintf(fields, sizeof fields, " type=%d clusters=%d", type, available);
    int ok = type == MC_TYPE_PS2 && (result == 0 || result == sceMcResChangedCard);
    finish(ok ? PASS : FAIL, ok ? 0 : result, fields);
}

static int test_storage(int booted)
{
    begin("storage", "Reading GAME.PAK and loading scene");
    if (!booted) { skip(DEPENDENCY); return 0; }
    const char *error = loader_open(&pak);
    if (!error) error = loader_scene(&pak, pak.header->startup_scene);
    if (error) {
        printf("P2E storage failure %s\n", error);
        finish(FAIL, 0, " call=1");
        return 0;
    }
    P2eResult code = p2e_world_init(&world, &pak, pak.header->startup_scene, arena, sizeof arena);
    char fields[48];
    snprintf(fields, sizeof fields, " bytes=%u", (unsigned)loader_bytes());
    finish(code == P2E_OK ? PASS : FAIL, code, fields);
    return code == P2E_OK;
}

static void test_audio(int loaded)
{
    begin("audio", "Starting resident theme");
    if (!loaded) { skip(DEPENDENCY); return; }
    if (world.scene->music == P2E_NONE) { skip(NO_MUSIC); return; }
    const P2eSoundHeader *music = p2e_pak_blob(&pak, world.scene->music);
    if (!music || music->stream_offset) { skip(NO_MUSIC); return; }
    if (audio_init(&pak, boot_pak_path()) || audio_silent_reason()) {
        finish(FAIL, 0, " call=1");
        return;
    }
    audio_scene(&world);
    scr_printf("      Hear music? CROSS yes / CIRCLE no / SQUARE unsure\n");
    finish(prompt(PAD_CROSS), 0, "");
}

static void test_render(int loaded)
{
    begin("render", "Showing platformer for three seconds");
    if (!loaded) { skip(DEPENDENCY); return; }
    DelayThread(500000);
    // The game renderer owns GS until we return to the diagnostic console.
    RenderStats stats;
    const char *error = renderer_init();
    if (!error) error = renderer_scene(&pak, pak.header->startup_scene);
    if (!error) error = renderer_frame(&world, &stats);
    if (!error) DelayThread(3000000);
    screen();
    if (error) {
        scr_printf("    render   /   %s\n", error);
        finish(FAIL, 0, "");
        return;
    }
    scr_printf("    render   /   Saw a clear platformer scene?\n");
    scr_printf("    CROSS yes / CIRCLE no / SQUARE unsure\n");
    char fields[48];
    snprintf(fields, sizeof fields, " sprites=%u", stats.sprites);
    finish(prompt(PAD_CROSS), 0, fields);
}

static int write_report(void)
{
    const char *path = boot_pak_path(), *slash = strrchr(path, '/');
    char file[256];
    int n = snprintf(file, sizeof file, "%.*sP2EDIAG.TXT", slash ? (int)(slash + 1 - path) : 0, path);
    if (n < 0 || n >= (int)sizeof file) return 0;
    int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return 0;
    size_t done = 0;
    while (done < used) {
        ssize_t written = write(fd, report + done, used - done);
        if (written <= 0) break;
        done += written;
    }
    return close(fd) == 0 && done == used;
}

int main(int argc, char **argv)
{
    screen();
    begin("boot", "Starting USB or host services");
    memory_init();
    const char *path = argc && argv && argv[0] ? argv[0] : "";
    int allowed = !strncmp(path, "host:", 5) || !strncmp(path, "host0:", 6) ||
                  !strncmp(path, "mass:", 5) || (!strncmp(path, "mass", 4) &&
                  path[4] >= '0' && path[4] <= '9' && path[5] == ':');
    int booted = allowed && !boot_start(argc, argv);
    char fields[96];
    snprintf(fields, sizeof fields, " usb=%d reason=%d", !strncmp(path, "mass", 4), allowed ? 0 : BAD_PATH);
    finish(booted ? PASS : FAIL, 0, fields);

    begin("modules", "Loading SIO2 and pad drivers");
    int modules = booted && !boot_load_pad_modules();
    if (!booted) skip(DEPENDENCY);
    else finish(modules ? PASS : FAIL, 0, "");

    begin("iop", "Loading memory probe");
    if (!booted) skip(DEPENDENCY);
    else if (!probe_start()) finish(FAIL, 0, "");
    else {
        const IopMemory *m = probe_latest();
        snprintf(fields, sizeof fields, " free=%u largest=%u", m->total, m->largest);
        finish(PASS, 0, fields);
    }
    begin("memory", "Checking EE heap and stack");
    MemoryBuffers buffers = {0, loader_capacity(), 0, sizeof arena};
    const char *error = memory_report(&buffers);
    extern char _end, _ftext;
    snprintf(fields, sizeof fields, " image=%u", (unsigned)(&_end - &_ftext));
    finish(error ? FAIL : memory_stack_known() ? PASS : UNKNOWN, 0, fields);

    test_pad(modules);
    begin("video", "Text clear? CROSS yes / CIRCLE no / SQUARE unsure");
    finish(prompt(PAD_CROSS), 0, "");
    test_timing();
    int loaded = test_storage(booted);
    test_audio(loaded);
    test_card();
    test_render(loaded);

    scr_clear();
    scr_setXY(0, 2);
    scr_printf("    MERCURY   /   PS2 DIAGNOSTIC     %s\n\n", crash_build);
    for (unsigned i = 0; i < row_count; ++i) scr_printf("    %s\n", rows[i]);
    begin("summary", "Collecting results");
    const char *result = counts[FAIL] ? "FAIL" : "PASS";
    size_t start = used;
    append("P2E diag v=1 step=summary result=%s pass=%u fail=%u skip=%u unknown=%u\n",
           result, counts[PASS], counts[FAIL], counts[SKIP], counts[UNKNOWN]);
    if (!overflow) fputs(report + start, stdout);
    scr_printf("\n    %s     Pass %u   Fail %u   Skip %u   Unknown %u\n",
               result, counts[PASS], counts[FAIL], counts[SKIP], counts[UNKNOWN]);
    scr_printf("    summary   /   P2EDIAG.TXT\n");
    int saved = booted && !overflow && write_report();
    scr_printf("    %s\n", saved ? "Report saved. Safe to reset." : "Report NOT saved. Photograph this screen.");
    printf("P2E diagnostic saved=%d\n", saved);
    for (;;) SleepThread();
}
