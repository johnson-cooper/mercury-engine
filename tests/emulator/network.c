/* Test-only driver of the network build (tests/emulator/network.mjs). It plays
 * the console's side with the arena's scripted hunter, presses Start while
 * something can be tried again, prints the client's state after a result, and
 * measures the frames while connected. */
#include "../net/network.h"
#include "arena_tool.h"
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

enum { RETRY_FRAMES = 240, REPORT_FRAMES = 600 };

void __real_p2e_predict_command(P2ePredict *, P2eWorld *, uint32_t, uint32_t, const P2eNetInputSample *);
void __real_p2e_predict_reconcile(P2ePredict *, P2eWorld *, uint32_t, const P2eNetWorldActor *, uint32_t, uint32_t);
void __real_p2e_predict_show(P2ePredict *, P2eWorld *, uint32_t, unsigned);
void __real_p2e_interpolate_push(P2eInterpolate *, const P2eNetWorldSnapshot *);
void __real_p2e_interpolate_advance(P2eInterpolate *);
void __real_p2e_interpolate_write(P2eWorld *, const uint8_t *, const P2eNetWorldSnapshot *,
                                  const P2eNetWorldSnapshot *, float, uint32_t);

/* EE time in the two, in the frame under way and over the connected frames. */
static struct {
    uint64_t now, sum, worst;
} predicting, drawing;

#define TIMED(part, call)                                   \
    do {                                                    \
        const uint64_t began = GetTimerSystemTime();        \
        call;                                               \
        part.now += GetTimerSystemTime() - began;           \
    } while (0)

void __wrap_p2e_predict_command(P2ePredict *p, P2eWorld *w, uint32_t slot, uint32_t tick,
                                const P2eNetInputSample *sample)
{
    TIMED(predicting, __real_p2e_predict_command(p, w, slot, tick, sample));
}

void __wrap_p2e_predict_reconcile(P2ePredict *p, P2eWorld *w, uint32_t slot, const P2eNetWorldActor *actor,
                                  uint32_t next_tick, uint32_t input_tick)
{
    TIMED(predicting, __real_p2e_predict_reconcile(p, w, slot, actor, next_tick, input_tick));
}

void __wrap_p2e_predict_show(P2ePredict *p, P2eWorld *w, uint32_t slot, unsigned ticks)
{
    TIMED(predicting, __real_p2e_predict_show(p, w, slot, ticks));
}

void __wrap_p2e_interpolate_push(P2eInterpolate *in, const P2eNetWorldSnapshot *snapshot)
{
    TIMED(drawing, __real_p2e_interpolate_push(in, snapshot));
}

void __wrap_p2e_interpolate_advance(P2eInterpolate *in)
{
    TIMED(drawing, __real_p2e_interpolate_advance(in));
}

void __wrap_p2e_interpolate_write(P2eWorld *w, const uint8_t *replicated, const P2eNetWorldSnapshot *from,
                                  const P2eNetWorldSnapshot *to, float fraction, uint32_t skip)
{
    TIMED(drawing, __real_p2e_interpolate_write(w, replicated, from, to, fraction, skip));
}

static ArenaHunt hunt;
static unsigned waited, sounds;
static int dumped, connected_before;
static struct {
    unsigned frames, late;
    uint64_t work, update, worst_work, worst_update;
} cost;

P2eNetInputSample __wrap_network_held(P2eWorld *w, const P2eInput *pad)
{
    P2eNetInputSample none = {0};
    (void)pad;
    return network_play()->state == P2E_NETPLAY_PLAYING ? arena_hunt(w, w->view_slot, &hunt) : none;
}

static unsigned us(uint64_t ticks)
{
    return (unsigned)(ticks * 1000000u / kBUSCLK);
}

static void costs(const char *when)
{
    const unsigned n = cost.frames ? cost.frames : 1u;
    printf("P2E nettest cost=%s frames=%u late=%u work_avg_us=%u work_max_us=%u update_avg_us=%u "
           "update_max_us=%u sounds=%u\n", when, cost.frames, cost.late, us(cost.work / n), us(cost.worst_work),
           us(cost.update / n), us(cost.worst_update), sounds);
    printf("P2E nettest feel=%s predict_avg_us=%u predict_max_us=%u interpolate_avg_us=%u "
           "interpolate_max_us=%u\n", when, us(predicting.sum / n), us(predicting.worst), us(drawing.sum / n),
           us(drawing.worst));
}

/* What prediction did, distances in thousandths of a unit. */
static void corrections(const P2eNetArenaClient *arena)
{
    const P2ePredictStats *s = &arena->predict.stats;
    printf("P2E nettest predicted commands=%u replayed=%u reconciled=%u corrected=%u snapped=%u overflow=%u "
           "error_avg_milli=%u error_max_milli=%u held=%u resyncs=%u actors=%u\n",
           (unsigned)s->commands, (unsigned)s->replayed, (unsigned)s->reconciled, (unsigned)s->corrected,
           (unsigned)s->snapped, (unsigned)s->overflow,
           (unsigned)(s->corrected ? s->error_sum * 1000.0f / (float)s->corrected : 0.0f),
           (unsigned)(s->error_max * 1000.0f), (unsigned)arena->interpolate.held,
           (unsigned)arena->interpolate.resyncs,
           (unsigned)(arena->interpolate.count
                          ? arena->interpolate.ring[arena->interpolate.newest].actor_count : 0u));
}

int __wrap_network_frame(P2eWorld *w, unsigned buttons)
{
    const P2eNetPlay *play = network_play();
    P2eNetArenaClient *arena = play->game.self;
    const int won = arena && arena->game.var[ARENA_WINNER_VAR];
    // Once, when the server has gone after a result: what this console holds.
    if (won && play->state == P2E_NETPLAY_SERVER_GONE && !dumped) {
        dumped = 1;
        corrections(arena);
        printf("P2E nettest final\n");
        p2e_netarena_client_authority(arena, w); /* compare what the server sent */
        arena_write_client(stdout, arena, play->game.world);
        printf("P2E nettest end winner=%d side=%u\n", (int)arena->game.var[ARENA_WINNER_VAR],
               (unsigned)play->game.world->view_slot);
        costs("match");
    }
    if (!dumped && p2e_netplay_retryable((P2eNetPlayState)play->state)) {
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
    // A frame is one of the connection's when the one before it was too.
    if (connected && connected_before && previous) {
        predicting.sum += predicting.now;
        drawing.sum += drawing.now;
        if (predicting.now > predicting.worst) predicting.worst = predicting.now;
        if (drawing.now > drawing.worst) drawing.worst = drawing.now;
        const uint64_t work = gap > s->vsync_ticks ? gap - s->vsync_ticks : 0;
        const int late = gap > period * 3 / 2;
        ++cost.frames;
        cost.late += (unsigned)late;
        cost.work += work;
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
    predicting.now = drawing.now = 0;
    __real_profile_frame(frame, scene, end, update, audio, draw, s, saving, dropped);
}
