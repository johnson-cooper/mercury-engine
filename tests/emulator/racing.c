/* Test-only driver: plays the racing template with the host test's replay and
 * samples the engine's per-present timer before the regular profiler logs it.
 * Started again with the same memory card it finds the best lap restored, and
 * only reports it. */
#include "replay.h"
#include "profile.h"
#include <graph.h>
#include <tamtypes.h>
#include <timer.h>

typedef struct Costs {
    uint64_t work, update, worst_work, worst_update;
    unsigned n, late;
} Costs;

static RacingReplay replay;
static Costs all, race, results, saves;
static int started, printed, restored, now = RK_MENU;

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __real_profile_frame(unsigned, unsigned, uint64_t, uint64_t, uint64_t, uint64_t, const RenderStats *, int, unsigned);

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    P2eInput input = {0, 0.0f, 0.0f, 0.0f, 0.0f};
    (void)pad;
    if (!started) racing_replay_init(&replay, RK_TIDY);
    started = 1;
    now = p2e_var(w, RK_V_STATE);
    /* A best lap on the start menu before any race came from the card. */
    if (now == RK_MENU && !replay.results_seen && p2e_var(w, RK_V_BEST) > 0) {
        ++restored;
        if (restored == 30) printf("P2E racing shot menu\n");
        if (restored == 240) printf("P2E racing best %d\nP2E racing done restored=1\n", (int)p2e_var(w, RK_V_BEST));
    } else {
        input = racing_input(&replay, w);
        if (replay.shot) printf("P2E racing shot %s\n", replay.shot);
    }
    __real_p2e_world_update(w, dt, &input);
}

static unsigned us(uint64_t ticks)
{
    return (unsigned)(ticks * 1000000u / kBUSCLK);
}

static void sample(Costs *c, uint64_t work, uint64_t update, int late)
{
    ++c->n;
    c->late += (unsigned)late;
    c->work += work;
    c->update += update;
    if (work > c->worst_work) c->worst_work = work;
    if (update > c->worst_update) c->worst_update = update;
}

static void costs(const char *name, const Costs *c)
{
    const unsigned n = c->n ? c->n : 1u;
    printf("P2E racing cost %s frames=%u late=%u work_avg_us=%u work_max_us=%u update_avg_us=%u update_max_us=%u\n",
           name, c->n, c->late, us(c->work / n), us(c->worst_work), us(c->update / n), us(c->worst_update));
}

void __wrap_profile_frame(unsigned frame, unsigned scene, uint64_t end, uint64_t update,
                          uint64_t audio, uint64_t draw, const RenderStats *s, int saving, unsigned dropped)
{
    static uint64_t previous;
    static unsigned last_scene;
    const uint64_t gap = end - previous;
    const uint64_t period = graph_get_region() == GRAPH_MODE_PAL ? kBUSCLK / 50 : kBUSCLK * 1001ull / 60000;
    if (previous && started && !printed && scene == last_scene) {
        const uint64_t work = gap > s->vsync_ticks ? gap - s->vsync_ticks : 0;
        const int late = gap > period * 3 / 2;
        if (saving) {
            sample(&saves, work, update, late);
        } else {
            sample(&all, work, update, late);
            if (now == RK_RACE) sample(&race, work, update, late);
            if (now == RK_RESULTS) sample(&results, work, update, late);
        }
    }
    previous = end;
    last_scene = scene;
    if (!printed && (replay.done || replay.failed)) {
        char line[96];
        int i;
        for (i = 0; racing_report(&replay, i, line, sizeof line); i++) printf("P2E racing result %s\n", line);
        costs("all", &all);
        costs("race", &race);
        costs("results", &results);
        costs("save", &saves);
        printf("P2E racing done pass=%d place=%u knocks=%d steps=%u dropped_ticks=%u\n",
               replay.done && !replay.failed, (unsigned)replay.place_at_finish, replay.knocks,
               (unsigned)replay.step, dropped);
        printed = 1;
    }
    __real_profile_frame(frame, scene, end, update, audio, draw, s, saving, dropped);
}
