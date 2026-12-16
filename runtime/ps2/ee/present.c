#include "profile.h"

#if P2E_PROFILE
#include <stdio.h>
#include <string.h>
#include <timer.h>

enum { WINDOW = 60, HISTORY = 120, BINS = 1024, WIDTH_US = 100 };

typedef struct {
    unsigned frame, scene, late, dropped, average, median, p95, longest;
    unsigned save, load, report, gif, vif, finish, vsync;
} Record;

static Record history[HISTORY];
static unsigned next, count;
static const Record *due; // a window's line, not printed yet
static struct {
    uint64_t gap, ticks[PROFILE_TIMERS], vif, vsync;
    unsigned sorted[WINDOW], n, late, dropped;
} window;
static struct {
    unsigned histogram[BINS], n, longest, late, dropped;
} run;

static unsigned us(uint64_t ticks)
{
    return (unsigned)(ticks * 1000000 / kBUSCLK);
}

void present_time(unsigned timer, uint64_t ticks)
{
    window.ticks[timer] += ticks;
}

// Store numbers, format only on output. Even ten decimal digits per field fit.
static int emit(int fd, const Record *r)
{
    char line[448];
    int n = snprintf(line, sizeof line,
        "P2E present v=1 frame=%u scene=%u presents=60 late=%u dropped_ticks=%u "
        "gap_avg_us=%u gap_p50_us=%u gap_p95_us=%u gap_max_us=%u "
        "save_us=%u load_us=%u report_us=%u gif_wait_us=%u vif_wait_us=%u "
        "finish_wait_us=%u vsync_us=%u\n",
        r->frame, r->scene, r->late, r->dropped, r->average, r->median, r->p95, r->longest,
        r->save, r->load, r->report, r->gif, r->vif, r->finish, r->vsync);
    if (n < 0 || n >= (int)sizeof line) return 0;
    if (fd < 0) return fputs(line, stdout) >= 0;
    return profile_write_line(fd, line);
}

void present_frame(unsigned frame, unsigned scene, uint64_t gap, int late,
                   unsigned dropped, const RenderStats *stats)
{
    // Flip zero anchors the clock. Discard startup waits before that flip.
    if (!frame) {
        memset(&window, 0, sizeof window);
        return;
    }
    window.gap += gap;
    window.late += late;
    window.dropped += dropped - run.dropped;
    window.vif += stats->vif_ticks;
    window.vsync += stats->vsync_ticks;
    unsigned duration = us(gap), bin = duration / WIDTH_US;
    ++run.histogram[bin < BINS ? bin : BINS - 1];
    ++run.n;
    run.late += late;
    run.dropped = dropped;
    if (duration > run.longest) run.longest = duration;

    unsigned i = window.n++;
    while (i && window.sorted[i - 1] > duration) {
        window.sorted[i] = window.sorted[i - 1];
        --i;
    }
    window.sorted[i] = duration;
    if (window.n != WINDOW) return;
    history[next] = (Record){
        frame, scene, window.late, window.dropped, us(window.gap / WINDOW),
        window.sorted[29], window.sorted[56], window.sorted[59],
        us(window.ticks[PROFILE_SAVE]), us(window.ticks[PROFILE_LOAD]),
        us(window.ticks[PROFILE_REPORT]), us(window.ticks[PROFILE_GIF] / WINDOW),
        us(window.vif / WINDOW), us(window.ticks[PROFILE_FINISH] / WINDOW),
        us(window.vsync / WINDOW)
    };
    due = &history[next];
    next = (next + 1) % HISTORY;
    if (count < HISTORY) ++count;
    memset(&window, 0, sizeof window);
}

void present_print(void)
{
    if (due && !emit(-1, due)) printf("P2E ERROR present output failed\n");
    due = NULL;
}

int present_write(int fd)
{
    for (unsigned i = 0; i < count; ++i)
        if (!emit(fd, &history[(next + HISTORY - count + i) % HISTORY])) return 0;
    // Nearest rank, upper edge of its bin, capped by exact maximum.
    unsigned rank = run.n - run.n / 100, p99 = run.longest;
    for (unsigned i = 0; i < BINS - 1; ++i) {
        if (rank <= run.histogram[i]) {
            unsigned edge = (i + 1) * WIDTH_US - 1;
            if (edge < p99) p99 = edge;
            break;
        }
        rank -= run.histogram[i];
    }
    char line[192];
    int n = snprintf(line, sizeof line, "P2E present-total v=1 presents=%u late=%u "
                     "dropped_ticks=%u gap_p99_us=%u gap_max_us=%u\n",
                     run.n, run.late, run.dropped, p99, run.longest);
    return n > 0 && n < (int)sizeof line && profile_write_line(fd, line);
}
#else
typedef int present_disabled;
#endif
