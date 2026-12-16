/* Test-only driver. Use the same pad policy as the host test, and sample
 * the engine's per-present timer before the regular profiler logs it. */
#include "replay.h"
#include "profile.h"
#include <graph.h>
#include <tamtypes.h>
#include <timer.h>

typedef struct Costs {
    uint64_t work, update, submit, audio, wait, worst_work, worst_update;
    unsigned n, late;
} Costs;

static ArenaReplay replay;
static Costs match, stress;
static unsigned steps;
static int finished, active_frame;
static char result[256];

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __real_profile_frame(unsigned, unsigned, uint64_t, uint64_t, uint64_t, uint64_t, const RenderStats *, int, unsigned);

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    const P2eInput input = arena_input(w);
    const int before = replay.stress_frames;
    (void)pad;
    if (!finished) arena_record(&replay, &input);
    __real_p2e_world_update(w, dt, &input);
    if (finished) return;
    ++steps;
    arena_watch(w, &replay);
    active_frame |= replay.stress_frames != before;
    if (steps >= ARENA_STEPS || p2e_var(w, 7)) {
        arena_report(w, &replay, result, sizeof result);
        finished = arena_pass(w, &replay) ? 1 : -1;
    }
}

static unsigned us(uint64_t ticks)
{
    return (unsigned)(ticks * 1000000u / kBUSCLK);
}

static void sample(Costs *c, uint64_t work, uint64_t update, uint64_t audio, uint64_t draw, const RenderStats *s, int late)
{
    const uint64_t non_submit = s->vsync_ticks + s->finish_ticks;
    ++c->n;
    c->late += (unsigned)late;
    c->work += work;
    c->update += update;
    c->audio += audio;
    c->wait += s->finish_ticks;
    c->submit += draw > non_submit ? draw - non_submit : 0;
    if (work > c->worst_work) c->worst_work = work;
    if (update > c->worst_update) c->worst_update = update;
}

static void costs(const char *name, const Costs *c)
{
    const unsigned n = c->n ? c->n : 1u;
    printf("P2E arena %s frames=%u late=%u work_avg_us=%u work_max_us=%u update_avg_us=%u update_max_us=%u "
           "submit_avg_us=%u audio_avg_us=%u gs_wait_avg_us=%u\n", name, c->n, c->late,
           us(c->work / n), us(c->worst_work), us(c->update / n), us(c->worst_update),
           us(c->submit / n), us(c->audio / n), us(c->wait / n));
}

void __wrap_profile_frame(unsigned frame, unsigned scene, uint64_t end, uint64_t update,
                          uint64_t audio, uint64_t draw, const RenderStats *s, int saving, unsigned dropped)
{
    static uint64_t previous;
    const uint64_t gap = end - previous;
    const uint64_t period = graph_get_region() == GRAPH_MODE_PAL ? kBUSCLK / 50 : kBUSCLK * 1001ull / 60000;
    if (previous && steps && finished != 2) {
        const uint64_t work = gap > s->vsync_ticks ? gap - s->vsync_ticks : 0;
        const int late = gap > period * 3 / 2;
        sample(&match, work, update, audio, draw, s, late);
        if (active_frame) sample(&stress, work, update, audio, draw, s, late);
    }
    previous = end;
    active_frame = 0;
    if (finished == 1 || finished == -1) {
        printf("P2E arena result %s\n", result);
        printf("P2E arena steps=%u stress=%d max_projectiles=%d\n", steps, replay.stress_frames, replay.max_projectiles);
        costs("match", &match);
        costs("active", &stress);
        printf("P2E arena done pass=%d dropped_ticks=%u\n", finished == 1, dropped);
        finished = 2;
    }
    __real_profile_frame(frame, scene, end, update, audio, draw, s, saving, dropped);
}
