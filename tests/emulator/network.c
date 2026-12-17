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
}

int __wrap_network_frame(P2eWorld *w, unsigned buttons)
{
    const P2eNetPlay *play = network_play();
    const int won = play->arena && play->arena->game.var[ARENA_WINNER_VAR];
    // Once, when the server has gone after a result: what this console holds.
    if (won && play->state == P2E_NETPLAY_SERVER_GONE && !dumped) {
        dumped = 1;
        printf("P2E nettest final\n");
        p2e_netarena_client_authority(play->arena, w); /* compare what the server sent */
        arena_write_client(stdout, play->arena, play->world);
        printf("P2E nettest end winner=%d side=%u\n", (int)play->arena->game.var[ARENA_WINNER_VAR],
               (unsigned)play->world->view_slot);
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
    __real_profile_frame(frame, scene, end, update, audio, draw, s, saving, dropped);
}
