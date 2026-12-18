/* Test-only driver of the network build (tests/emulator/network.mjs). It plays
 * the console's side with the arena's scripted hunter, presses Start while
 * something can be tried again, prints the client's state after a result, and
 * measures the frames while connected. With a server that holds a ready check
 * it presses Start for its seat, as a player would, and a frame that changes
 * the scene (the next map of the rotation) is a load and is counted apart. */
#include "../net/network.h"
#include "arena_tool.h"
#include "audio.h"
#include "profile.h"
#include "p2e/udp.h"

#include <graph.h>
#include <stdio.h>
#include <string.h>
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
#ifdef P2E_SOAK
static struct {
    uint64_t predict, reconcile, move;
    unsigned frame, steps, most_steps;
} window;
static uint64_t reconcile_now;
static unsigned replay_steps;
static struct {
    uint64_t last;
    unsigned datagrams, empty, gap_ms, gap_empty;
} receiving;

void __real_p2e_actor_move(P2eWorld *, uint32_t, const P2eInput *, uint32_t);
P2eUdpResult __real_p2e_udp_receive(const P2eUdpSocket *, P2eUdpEndpoint *, void *, size_t, size_t *);

P2eUdpResult __wrap_p2e_udp_receive(const P2eUdpSocket *socket, P2eUdpEndpoint *peer,
                                    void *data, size_t capacity, size_t *length)
{
    const P2eUdpResult result = __real_p2e_udp_receive(socket, peer, data, capacity, length);
    if (result == P2E_UDP_OK) {
        const uint64_t now = GetTimerSystemTime();
        if (receiving.last && now - receiving.last >= kBUSCLK) {
            receiving.gap_ms = (unsigned)((now - receiving.last) / (kBUSCLK / 1000u));
            receiving.gap_empty = receiving.empty;
        }
        receiving.last = now;
        receiving.empty = 0;
        ++receiving.datagrams;
    } else if (result == P2E_UDP_WOULD_BLOCK) {
        ++receiving.empty;
    }
    return result;
}

void __wrap_p2e_actor_move(P2eWorld *w, uint32_t slot, const P2eInput *input, uint32_t pressed)
{
    const uint64_t began = GetTimerSystemTime();
    __real_p2e_actor_move(w, slot, input, pressed);
    const uint64_t elapsed = GetTimerSystemTime() - began;
    if (elapsed > window.move) window.move = elapsed;
}
#endif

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
#ifdef P2E_SOAK
    const uint32_t replayed = p->stats.replayed;
    const uint64_t before = predicting.now;
#endif
    TIMED(predicting, __real_p2e_predict_reconcile(p, w, slot, actor, next_tick, input_tick));
#ifdef P2E_SOAK
    replay_steps += p->stats.replayed - replayed;
    reconcile_now += predicting.now - before;
#endif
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
static unsigned waited, sounds, frames_ready, shown_scene = ~0u, loads;
static int dumped, connected_before;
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
            if (!(info->ready & (1u << w->view_slot)) && (frames_ready++ / 30u) % 2u == 0) none.buttons = P2E_PAD_START;
            return none;
        }
        if (info->state != P2E_NETMATCH_PLAYING) return none;
    }
    return arena_hunt(w, w->view_slot, &hunt);
}

static unsigned us(uint64_t ticks)
{
    return (unsigned)(ticks * 1000000u / kBUSCLK);
}

/* Frame work of the connected frames, by 20 us; longer shares the last bin. */
enum { WORK_BINS = 2000, WORK_BIN_US = 20, CHECK_TICKS = 600 };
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

static void percentiles(const char *when)
{
    printf("P2E nettest work=%s p50_us=%u p95_us=%u p99_us=%u over=%u\n", when, work_at(50), work_at(95), work_at(99),
           work_count);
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
    printf("P2E nettest feel=%s predict_avg_us=%u predict_max_us=%u interpolate_avg_us=%u "
           "interpolate_max_us=%u\n", when, us(predicting.sum / n), us(predicting.worst), us(drawing.sum / n),
           us(drawing.worst));
    percentiles(when);
}

/* What prediction did, distances in thousandths of a unit. */
static void corrections(const P2eNetArenaClient *arena)
{
    const P2ePredictStats *s = &arena->predict.stats;
    printf("P2E nettest predicted commands=%u replayed=%u reconciled=%u corrected=%u snapped=%u overflow=%u "
           "error_avg_milli=%u error_max_milli=%u held=%u resyncs=%u actors=%u "
           "budget_fallbacks=%u budget_switches=%u switch_max_milli=%u\n",
           (unsigned)s->commands, (unsigned)s->replayed, (unsigned)s->reconciled, (unsigned)s->corrected,
           (unsigned)s->snapped, (unsigned)s->overflow,
           (unsigned)(s->corrected ? s->error_sum * 1000.0f / (float)s->corrected : 0.0f),
           (unsigned)(s->error_max * 1000.0f), (unsigned)arena->interpolate.held,
           (unsigned)arena->interpolate.resyncs,
           (unsigned)(arena->interpolate.count
                          ? arena->interpolate.ring[arena->interpolate.newest].actor_count : 0u),
           (unsigned)s->budget_fallbacks, (unsigned)s->budget_switches, (unsigned)(s->budget_switch_max * 1000.0f));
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
#ifdef P2E_SOAK
    /* The long run: a match follows a match, and nothing ends the retrying. */
    dumped = 1;
    static unsigned taken;
    if (play->state == P2E_NETPLAY_PLAYING && arena->link.accepted != taken && arena->link.next_tick % CHECK_TICKS == 0) {
        p2e_netarena_client_authority(arena, w);
        arena_write_client(stdout, arena, play->game.world);
    }
    taken = arena->link.accepted;
    if (p2e_netplay_retryable((P2eNetPlayState)play->state)) {
#else
    if (!dumped && p2e_netplay_retryable((P2eNetPlayState)play->state)) {
#endif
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
#ifdef P2E_SOAK
    const P2eNetArenaClient *arena = network_play()->game.self;
    const P2ePredictReplayBudget *budget = arena ? arena->predict.budget : NULL;
    if (receiving.gap_ms) {
        printf("P2E nettest receive_gap frame=%u gap_ms=%u empty=%u datagrams=%u\n",
               frame, receiving.gap_ms, receiving.gap_empty, receiving.datagrams);
        receiving.gap_ms = 0;
    }
    if (budget && (replay_steps > budget->steps || reconcile_now > (uint64_t)6000 * kBUSCLK / 1000000u))
        printf("P2E nettest replay exceeded budget frame=%u steps=%u reconcile_us=%u\n",
               frame, replay_steps, us(reconcile_now));
    if (predicting.now > window.predict) {
        window.predict = predicting.now;
        window.frame = frame;
        window.steps = replay_steps;
    }
    if (reconcile_now > window.reconcile) window.reconcile = reconcile_now;
    if (replay_steps > window.most_steps) window.most_steps = replay_steps;
#endif
    if (loading && previous) {
        // The frame that changes the scene: a load, not a late frame.
        ++loads;
        if (gap > cost.worst_load) cost.worst_load = gap;
        printf("P2E nettest load frame=%u scene=%u gap_us=%u\n", frame, scene, us(gap));
    } else if (connected && connected_before && previous) {
        // A frame is one of the connection's when the one before it was too.
        predicting.sum += predicting.now;
        drawing.sum += drawing.now;
        if (predicting.now > predicting.worst) predicting.worst = predicting.now;
        if (drawing.now > drawing.worst) drawing.worst = drawing.now;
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
#ifdef P2E_SOAK
            printf("P2E nettest window frame=%u worst_frame=%u predict_max_us=%u replay_steps=%u "
                   "reconcile_max_us=%u most_steps=%u move_max_us=%u\n", frame, window.frame,
                   us(window.predict), window.steps, us(window.reconcile), window.most_steps, us(window.move));
            corrections(network_play()->game.self);
            memset(&window, 0, sizeof window);
#endif
        }
    }
    connected_before = connected;
    previous = end;
    predicting.now = drawing.now = 0;
#ifdef P2E_SOAK
    replay_steps = 0;
    reconcile_now = 0;
#endif
    __real_profile_frame(frame, scene, end, update, audio, draw, s, saving, dropped);
}
