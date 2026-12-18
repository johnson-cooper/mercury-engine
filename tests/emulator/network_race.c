/* Test-only driver of the network build of the race (tests/emulator/network.mjs, case race). It
 * plays the console's side with the race's pilot (the engine's computer driver on the predicted
 * car), presses Start while a ready check waits for it, prints what the console holds of every
 * race at its results, and measures the frames while connected. The cost of prediction is the
 * time in the vehicle calls: p2e_vehicle_advance is the step run again after each snapshot (up
 * to P2E_NETRACE_REPLAY_MAX commands) and for each new command; restore and pose put a car
 * where it is drawn. The pilot's own cost is the test's and counted apart. */
#include "../net/network.h"
#include "audio.h"
#include "profile.h"

#include <graph.h>
#include <stdio.h>
#include <tamtypes.h>
#include <timer.h>

P2eNetInputSample __real_network_held(P2eWorld *, const P2eInput *);
int __real_network_frame(P2eWorld *, unsigned);
void __real_audio_update(P2eWorld *);
void __real_profile_frame(unsigned, unsigned, uint64_t, uint64_t, uint64_t, uint64_t, const RenderStats *, int, unsigned);
int __real_p2e_vehicle_advance(P2eWorld *, P2eVehicleState *);
int __real_p2e_vehicle_restore(P2eWorld *, const P2eVehicleState *);
int __real_p2e_vehicle_pose(P2eWorld *, const P2eVehicleState *);
int __real_p2e_vehicle_computer(P2eWorld *, P2eVehicleState *, float);
int __real_p2e_vehicle_follow(P2eWorld *, P2eVehicleState *, const float[3]);

enum { RETRY_FRAMES = 240, REPORT_FRAMES = 600, RESULT_FRAMES = 90 };

/* EE time in each, in the frame under way, summed over the connected frames, and the worst frame. */
static struct {
    uint64_t now, sum, worst;
    unsigned calls_now, calls_worst;
} advancing, showing, piloting;

#define TIMED(part, call)                                   \
    do {                                                    \
        const uint64_t began = GetTimerSystemTime();        \
        call;                                               \
        part.now += GetTimerSystemTime() - began;           \
        ++part.calls_now;                                   \
    } while (0)

int __wrap_p2e_vehicle_advance(P2eWorld *w, P2eVehicleState *s)
{
    int result;
    TIMED(advancing, result = __real_p2e_vehicle_advance(w, s));
    return result;
}

int __wrap_p2e_vehicle_restore(P2eWorld *w, const P2eVehicleState *s)
{
    int result;
    TIMED(showing, result = __real_p2e_vehicle_restore(w, s));
    return result;
}

int __wrap_p2e_vehicle_pose(P2eWorld *w, const P2eVehicleState *s)
{
    int result;
    TIMED(showing, result = __real_p2e_vehicle_pose(w, s));
    return result;
}

int __wrap_p2e_vehicle_computer(P2eWorld *w, P2eVehicleState *s, float skill)
{
    int result;
    TIMED(piloting, result = __real_p2e_vehicle_computer(w, s, skill));
    return result;
}

int __wrap_p2e_vehicle_follow(P2eWorld *w, P2eVehicleState *s, const float was[3])
{
    int result;
    TIMED(piloting, result = __real_p2e_vehicle_follow(w, s, was));
    return result;
}

static unsigned waited, sounds, frames_ready, shown_scene = ~0u, loads, results_seen, result_frames;
static int connected_before;
static struct {
    unsigned frames, late;
    uint64_t work, update, worst_work, worst_update, worst_load;
} cost;

P2eNetInputSample __wrap_network_held(P2eWorld *w, const P2eInput *pad)
{
    P2eNetInputSample none = {0};
    const P2eNetPlay *play = network_play();
    (void)pad;
    if (play->state != P2E_NETPLAY_PLAYING) return none;
    if (play->game.match && play->game.match->seen) {
        const P2eNetMatchInfo *info = &play->game.match->info;
        if (info->state == P2E_NETMATCH_READY) {
            // The ready check: Start, once per second, until the seat shows ready.
            P2eNetRaceClient *race = play->game.self;
            if (!(info->ready & (1u << race->slot)) && (frames_ready++ / 30u) % 2u == 0) none.buttons = P2E_PAD_START;
            return none;
        }
        if (info->state != P2E_NETMATCH_PLAYING) return none;
    }
    p2e_netrace_client_pilot(play->game.self, w, &none);
    return none;
}

static unsigned us(uint64_t ticks)
{
    return (unsigned)(ticks * 1000000u / kBUSCLK);
}

/* Frame work of the connected frames, by 20 us; longer shares the last bin. */
enum { WORK_BINS = 2000, WORK_BIN_US = 20 };
static unsigned work_bins[WORK_BINS], work_count;

static unsigned work_at(unsigned percent)
{
    const unsigned wanted = (unsigned)(((unsigned long long)work_count * percent + 99u) / 100u);
    unsigned i, seen = 0;
    for (i = 0; i < WORK_BINS; ++i) {
        seen += work_bins[i];
        if (seen && seen >= wanted) return (i + 1u) * WORK_BIN_US;
    }
    return 0;
}

static void count_work(unsigned microseconds)
{
    const unsigned bin = microseconds / WORK_BIN_US;
    ++work_bins[bin < WORK_BINS ? bin : WORK_BINS - 1u];
    ++work_count;
}

static void costs(const char *when)
{
    const unsigned n = cost.frames ? cost.frames : 1u;
    printf("P2E nettest cost=%s frames=%u late=%u work_avg_us=%u work_max_us=%u update_avg_us=%u "
           "update_max_us=%u sounds=%u loads=%u load_max_us=%u\n", when, cost.frames, cost.late, us(cost.work / n),
           us(cost.worst_work), us(cost.update / n), us(cost.worst_update), sounds, loads, us(cost.worst_load));
    printf("P2E nettest feel=%s advance_avg_us=%u advance_max_us=%u advance_calls_max=%u show_avg_us=%u "
           "show_max_us=%u pilot_avg_us=%u pilot_max_us=%u\n", when, us(advancing.sum / n), us(advancing.worst),
           advancing.calls_worst, us(showing.sum / n), us(showing.worst), us(piloting.sum / n), us(piloting.worst));
    printf("P2E nettest work=%s p50_us=%u p95_us=%u p99_us=%u over=%u\n", when, work_at(50), work_at(95), work_at(99),
           work_count);
}

/* What prediction did, distances in thousandths of a metre. */
static void corrections(const P2eNetRaceClient *race)
{
    const P2eNetRaceStats *s = &race->stats;
    printf("P2E nettest predicted commands=%u replayed=%u reconciled=%u corrected=%u blended=%u snapped=%u "
           "skipped=%u most_replayed=%u error_avg_milli=%u error_max_milli=%u resyncs=%u\n",
           (unsigned)s->commands, (unsigned)s->replayed, (unsigned)s->reconciled, (unsigned)s->corrected,
           (unsigned)s->blended, (unsigned)s->snapped, (unsigned)s->skipped, (unsigned)s->most_replayed,
           (unsigned)(s->corrected ? s->error_sum * 1000.0f / (float)s->corrected : 0.0f),
           (unsigned)(s->error_max * 1000.0f), (unsigned)race->resyncs);
}

/* What the console holds of the race that has ended: the places and times the server sent. */
static void result(P2eNetRaceClient *race, P2eWorld *w)
{
    unsigned n;
    ++results_seen;
    printf("P2E nettest result race=%u slot=%u cars=%u\n", results_seen, (unsigned)race->slot, (unsigned)race->cars);
    for (n = 0; n < race->cars && n < P2E_NETRACE_CARS; ++n) {
        const P2eVehicleState *car = p2e_vehicle(w, race->entity[n]);
        if (!car) continue;
        printf("P2E nettest car n=%u place=%u finished=%u laps=%u finish_steps=%u\n", n, (unsigned)car->place,
               car->finish_steps ? 1u : 0u, (unsigned)car->lap, (unsigned)car->finish_steps);
    }
    corrections(race);
    costs("race");
}

int __wrap_network_frame(P2eWorld *w, unsigned buttons)
{
    const P2eNetPlay *play = network_play();
    P2eNetRaceClient *race = play->game.self;
    const int ended = play->game.match && play->game.match->seen &&
                      play->game.match->info.state == P2E_NETMATCH_RESULTS;
    // A second after the results arrive, once a race: what this console holds.
    if (ended) {
        if (++result_frames == RESULT_FRAMES) result(race, play->game.world);
    } else {
        result_frames = 0;
    }
    if (p2e_netplay_retryable((P2eNetPlayState)play->state)) {
        if (++waited >= RETRY_FRAMES) {
            waited = 0;
            buttons |= P2E_PAD_START;
            printf("P2E nettest retry state=%s\n", p2e_netplay_name((P2eNetPlayState)play->state));
        }
    } else {
        waited = 0;
    }
    return __real_network_frame(w, buttons);
}

void __wrap_audio_update(P2eWorld *w)
{
    sounds += w->sound_count;
    __real_audio_update(w);
}

void __wrap_profile_frame(unsigned frame, unsigned scene, uint64_t end, uint64_t update,
                          uint64_t audio, uint64_t draw, const RenderStats *s, int saving, unsigned dropped)
{
    static uint64_t previous;
    static unsigned since;
    const uint64_t gap = end - previous;
    const uint64_t period = graph_get_region() == GRAPH_MODE_PAL ? kBUSCLK / 50 : kBUSCLK * 1001ull / 60000;
    const int state = network_play()->state;
    const int connected = state == P2E_NETPLAY_WAITING || state == P2E_NETPLAY_PLAYING;
    const int loading = shown_scene != ~0u && scene != shown_scene;
    shown_scene = scene;
    if (loading && previous) {
        // The frame that changes the scene: a load, not a late frame.
        ++loads;
        if (gap > cost.worst_load) cost.worst_load = gap;
        printf("P2E nettest load frame=%u scene=%u gap_us=%u\n", frame, scene, us(gap));
    } else if (connected && connected_before && previous) {
        // A frame is one of the connection's when the one before it was too.
        advancing.sum += advancing.now;
        showing.sum += showing.now;
        piloting.sum += piloting.now;
        if (advancing.now > advancing.worst) {
            advancing.worst = advancing.now;
            advancing.calls_worst = advancing.calls_now;
        }
        if (showing.now > showing.worst) showing.worst = showing.now;
        if (piloting.now > piloting.worst) piloting.worst = piloting.now;
        const uint64_t work = gap > s->vsync_ticks ? gap - s->vsync_ticks : 0;
        const int late = gap > period * 3 / 2;
        ++cost.frames;
        cost.late += (unsigned)late;
        cost.work += work;
        count_work(us(work));
        cost.update += update;
        if (work > cost.worst_work) cost.worst_work = work;
        if (update > cost.worst_update) cost.worst_update = update;
        if (late) printf("P2E nettest late frame=%u gap_us=%u\n", frame, us(gap));
        if (++since == REPORT_FRAMES) {
            since = 0;
            costs("running");
        }
    }
    connected_before = connected;
    previous = end;
    advancing.now = showing.now = piloting.now = 0;
    advancing.calls_now = showing.calls_now = piloting.calls_now = 0;
    __real_profile_frame(frame, scene, end, update, audio, draw, s, saving, dropped);
}
