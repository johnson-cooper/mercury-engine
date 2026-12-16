/* Test-only driver: plays the rpg template with the host test's replay and
 * samples the engine's per-present timer before the regular profiler logs it. */
#include "replay.h"
#include "profile.h"
#include <graph.h>
#include <tamtypes.h>
#include <timer.h>

typedef struct Costs {
    uint64_t work, update, worst_work, worst_update;
    unsigned n, late;
} Costs;

static RpgReplay replay;
static Costs all, combat, menu, saves;
static int started, printed, fighting, in_menu;
static unsigned loads;

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __real_profile_frame(unsigned, unsigned, uint64_t, uint64_t, uint64_t, uint64_t, const RenderStats *, int, unsigned);

/* What this step's picture holds, for the cost tables. */
static void classify(P2eWorld *w)
{
    const int place = p2e_var(w, RV_PLACE), mode = p2e_var(w, RV_MODE);
    int i;
    if (place != RP_TOWN && place != RP_VAULT) return;
    in_menu |= mode == RM_BAG || mode == RM_BATTLE_BAG || mode == RM_COMMAND;
    fighting |= mode == RM_COMMAND || mode == RM_REPLY || mode == RM_BATTLE_BAG;
    if (place != RP_VAULT || mode != RM_WALK || p2e_var(w, RV_RULES) != 1) return;
    for (i = 0; i <= MIRE_KING; i++) {
        const uint32_t foe = rpg_nth(w, "foe", i);
        if (foe != P2E_NONE && p2e_enabled(w, foe) && rpg_distance2(w, foe) < 130.5f * 130.5f) fighting = 1;
    }
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    P2eInput input;
    (void)pad;
    if (!started) rpg_replay_init(&replay);
    started = 1;
    input = rpg_input(&replay, w);
    if (replay.shot) printf("P2E rpg shot %s\n", replay.shot);
    __real_p2e_world_update(w, dt, &input);
    classify(w);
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
    printf("P2E rpg cost %s frames=%u late=%u work_avg_us=%u work_max_us=%u update_avg_us=%u update_max_us=%u\n",
           name, c->n, c->late, us(c->work / n), us(c->worst_work), us(c->update / n), us(c->worst_update));
}

void __wrap_profile_frame(unsigned frame, unsigned scene, uint64_t end, uint64_t update,
                          uint64_t audio, uint64_t draw, const RenderStats *s, int saving, unsigned dropped)
{
    static uint64_t previous;
    static unsigned last_scene;
    const uint64_t gap = end - previous;
    const uint64_t period = graph_get_region() == GRAPH_MODE_PAL ? kBUSCLK / 50 : kBUSCLK * 1001ull / 60000;
    if (previous && started && !printed) {
        const uint64_t work = gap > s->vsync_ticks ? gap - s->vsync_ticks : 0;
        const int late = gap > period * 3 / 2;
        if (scene != last_scene) {
            ++loads; /* the frame that read the scene in */
        } else if (saving) {
            sample(&saves, work, update, late);
        } else {
            sample(&all, work, update, late);
            if (fighting) sample(&combat, work, update, late);
            if (in_menu) sample(&menu, work, update, late);
        }
    }
    previous = end;
    last_scene = scene;
    fighting = in_menu = 0;
    if (!printed && (replay.finished || replay.failed)) {
        if (replay.failed)
            printf("P2E rpg failed instruction=%d rules=%u\n", replay.failed - 1, (unsigned)replay.rules);
        printf("P2E rpg result %s\n", replay.result[0]);
        printf("P2E rpg result %s\n", replay.result[1]);
        costs("all", &all);
        costs("combat", &combat);
        costs("menu", &menu);
        costs("save", &saves);
        printf("P2E rpg done pass=%d scene_loads=%u dropped_ticks=%u\n", replay.finished && !replay.failed, loads, dropped);
        printed = 1;
    }
    __real_profile_frame(frame, scene, end, update, audio, draw, s, saving, dropped);
}
