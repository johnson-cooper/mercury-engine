#include "profile.h"

#if P2E_PROFILE
#include "audio.h"
#include "boot.h"
#include "sectors.h"
#include <fcntl.h>
#include <graph.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <timer.h>
#include <unistd.h>

enum { SAMPLES = 60, HISTORY = 120 };
static char headers[PROFILE_HEADERS][400], lines[HISTORY][576];
static const char *due; // a window's line, not printed yet
static unsigned next, count;
static int notice, held;
static unsigned remaining;

void profile_log(unsigned slot, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int len = vsnprintf(headers[slot], sizeof headers[slot], format, args);
    va_end(args);
    if (len < 0 || len >= (int)sizeof headers[slot]) {
        headers[slot][0] = 0;
        printf("P2E ERROR profile header overflow\n");
        return;
    }
    fputs(headers[slot], stdout);
}

int profile_write_line(int fd, const char *s)
{
    size_t left = strlen(s);
    while (left) {
        ssize_t n = write(fd, s, left);
        if (n <= 0) return 0;
        s += n;
        left -= n;
    }
    return 1;
}

static int save(void)
{
    // boot_pak_path is either relative to the SDK's cwd or normalized with '/'.
    const char *pak = boot_pak_path(), *slash = strrchr(pak, '/');
    if (!slash) slash = strrchr(pak, '\\'); // disc paths
    char path[256];
    int len = snprintf(path, sizeof path, "%.*sP2EPERF.TXT", slash ? (int)(slash + 1 - pak) : 0, pak);
    if (len < 0 || len >= (int)sizeof path) return 0;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return 0;
    int ok = 1;
    for (unsigned i = 0; ok && i < PROFILE_HEADERS; ++i)
        ok = profile_write_line(fd, headers[i]); // empty mem slot when disabled
    for (unsigned i = 0; ok && i < count; ++i)
        ok = profile_write_line(fd, lines[(next + HISTORY - count + i) % HISTORY]);
    if (ok) ok = present_write(fd);
    return close(fd) == 0 && ok;
}

int profile_pad(unsigned buttons)
{
    unsigned chord = P2E_PAD_SELECT | P2E_PAD_START;
    int down = (buttons & chord) == chord;
    int pressed = down && !held;
    held = down;
    if (pressed) {
        uint64_t start = GetTimerSystemTime();
        notice = save() ? 1 : -1;
        present_time(PROFILE_REPORT, GetTimerSystemTime() - start);
        remaining = 120;
        printf("P2E profile save=%s\n", notice > 0 ? "ok" : "failed");
    }
    return pressed;
}

int profile_notice(void)
{
    if (!remaining) return 0;
    --remaining;
    return notice;
}

typedef struct {
    uint64_t elapsed, work, update, audio, submit, wait, vsync, longest;
    unsigned sorted[SAMPLES], n, late;
    unsigned tris, clipped, culled, batches, binds, sprites, gif, chain, uploads;
    int uncertain_counts;
} Window;
static Window w;

static unsigned micros(uint64_t ticks)
{
    return (unsigned)(ticks * 1000000 / kBUSCLK);
}

static void report(unsigned frame, unsigned scene, const RenderStats *s)
{
    char iop[72] = "", geometry[80] = "";
    if (!w.uncertain_counts)
        snprintf(geometry, sizeof geometry, " tris=%u clipped=%u gif_qw=%u", w.tris, w.clipped, w.gif);
#if P2E_FEATURE_AUDIO
    AudioStatus audio;
    if (audio_status(&audio))
#if P2E_FEATURE_MUSIC_STREAM
        snprintf(iop, sizeof iop, " iop_free_bytes=%u stream_underruns=%u",
                 audio.iop_free, audio.underruns);
#else
        snprintf(iop, sizeof iop, " iop_free_bytes=%u", audio.iop_free);
#endif
#endif
    // Nearest rank for exactly 60 observations, zero based.
    int len = snprintf(lines[next], sizeof lines[next],
        "P2E perf v=1 frame=%u scene=%u frames=%u late=%u frame_avg_us=%u frame_max_us=%u "
        "work_avg_us=%u work_p50_us=%u work_p95_us=%u work_p99_us=%u work_max_us=%u "
        "update_us=%u audio_us=%u submit_us=%u gs_wait_us=%u vsync_us=%u%s "
        "culled=%u batches=%u binds=%u sprites=%u chain_qw=%u "
        "tex_upload_bytes=%u tex_bytes=%u clut_bytes=%u%s\n",
        frame, scene, w.n, w.late, micros(w.elapsed / w.n), micros(w.longest),
        micros(w.work / w.n), w.sorted[29], w.sorted[56], w.sorted[59], w.sorted[59],
        micros(w.update / w.n), micros(w.audio / w.n), micros(w.submit / w.n),
        micros(w.wait / w.n), micros(w.vsync / w.n), geometry, w.culled, w.batches,
        w.binds, w.sprites, w.chain, w.uploads, s->textures_bytes, s->clut_bytes, iop);
    if (len < 0 || len >= (int)sizeof lines[next]) {
        if (count == HISTORY) --count;
        printf("P2E ERROR profile line overflow\n");
        return;
    }
    due = lines[next];
    next = (next + 1) % HISTORY;
    if (count < HISTORY) ++count;
}

// While a sector is read a printed line waits for the read, and the frame with
// it: the reports are held until no read is in flight.
static void print_due(void)
{
    if (sectors_reading()) return;
    present_print();
    if (due) fputs(due, stdout);
    due = NULL;
}

void profile_frame(unsigned frame, unsigned scene, uint64_t end, uint64_t update,
                   uint64_t audio, uint64_t draw, const RenderStats *s, int saving, unsigned dropped)
{
    // Present to present includes the previous frame's logging and accounting.
    static uint64_t previous;
    uint64_t elapsed = end - previous;
    previous = end;
    static unsigned period;
    if (!period) period = graph_get_region() == GRAPH_MODE_PAL ? kBUSCLK / 50 : kBUSCLK * 1001ull / 60000;
    int late = elapsed > period * 3 / 2;
    present_frame(frame, scene, elapsed, late, dropped, s);
    if (!frame || saving) {
        print_due();
        return;
    }
    uint64_t work = elapsed - s->vsync_ticks;
    w.elapsed += elapsed;
    w.work += work;
    w.update += update;
    w.audio += audio;
    w.submit += draw - s->finish_ticks - s->vsync_ticks;
    w.wait += s->finish_ticks;
    w.vsync += s->vsync_ticks;
    w.uncertain_counts |= s->uncertain_counts;
    w.late += late;
    unsigned us = micros(work), i = w.n++;
    while (i && w.sorted[i - 1] > us) {
        w.sorted[i] = w.sorted[i - 1];
        --i;
    }
    w.sorted[i] = us;
#define PEAK(field, value) do { if ((value) > w.field) w.field = (value); } while (0)
    PEAK(longest, elapsed);
    PEAK(tris, s->triangles);
    PEAK(clipped, s->clipped);
    PEAK(culled, s->culled);
    PEAK(batches, s->submitted_batches);
    PEAK(binds, s->tex_binds);
    PEAK(sprites, s->sprites);
    PEAK(gif, s->gif_qw);
    PEAK(chain, s->chain_qw);
    PEAK(uploads, s->upload_bytes);
#undef PEAK
    if (w.n == SAMPLES) {
        report(frame, scene, s);
        memset(&w, 0, sizeof w);
    }
    print_due();
}
#else
typedef int profile_disabled;
#endif
