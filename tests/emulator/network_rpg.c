/* Test-only driver of the co-op network build (tests/emulator/network.mjs). It
 * plays the console's side with the role-playing game's scripted traveller, says
 * when there is something to photograph, prints what the client holds once the
 * server has gone after the ending, and measures the frames while connected. A
 * frame that changes the scene is a load and is counted apart. */
#include "../net/network.h"
#include "rpg_bot.h"
#include "rpg_tool.h"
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

enum { REPORT_FRAMES = 600 };

/* What to photograph, once each, when it has been on show for a while. */
enum { SHOT_TOWN, SHOT_TALK, SHOT_BAG, SHOT_VAULT, SHOT_TURN, SHOT_AWAY, SHOT_ENDING, SHOTS };
static const char *const shot_names[SHOTS] = {"town", "talk", "bag", "vault", "turn", "away", "ending"};
static const unsigned shot_after[SHOTS] = {240, 30, 20, 150, 30, 90, 120};
static unsigned shot_seen[SHOTS];

static RpgBot bot = {.rules = RPG_REAL}; /* picks only when the console sits first */
static unsigned sounds;
static int dumped, connected_before;
static struct {
    unsigned frames, late, loads;
    uint64_t work, update, worst_work, worst_update, worst_load;
} cost;

P2eNetInputSample __wrap_network_held(P2eWorld *w, const P2eInput *pad)
{
    P2eNetInputSample none = {0};
    (void)pad;
    return network_play()->state == P2E_NETPLAY_PLAYING ? rpg_bot(&bot, w) : none;
}

static unsigned us(uint64_t ticks)
{
    return (unsigned)(ticks * 1000000u / kBUSCLK);
}

static void costs(const char *when)
{
    const unsigned n = cost.frames ? cost.frames : 1u;
    printf("P2E nettest cost=%s frames=%u late=%u work_avg_us=%u work_max_us=%u update_avg_us=%u "
           "update_max_us=%u sounds=%u loads=%u load_max_us=%u\n", when, cost.frames, cost.late,
           us(cost.work / n), us(cost.worst_work), us(cost.update / n), us(cost.worst_update), sounds,
           cost.loads, us(cost.worst_load));
}

static void photograph(const P2eWorld *w)
{
    const int place = (int)p2e_var(w, RPG_V_PLACE), mode = (int)p2e_var(w, RPG_V_MODE);
    const int alone = !rpg_there(w, 0) || !rpg_there(w, 1);
    const int now[SHOTS] = {
        place == RPG_TOWN && mode == RPG_WALK,
        mode == RPG_TALK,
        mode == RPG_BAG,
        place == RPG_VAULT && mode == RPG_WALK,
        mode == RPG_COMMAND,
        (place == RPG_TOWN || place == RPG_VAULT) && alone,
        place == RPG_ENDING,
    };
    unsigned i;
    for (i = 0; i < SHOTS; ++i) {
        if (!now[i] || shot_seen[i] > shot_after[i]) continue;
        if (shot_seen[i]++ == shot_after[i]) printf("P2E nettest shot %s\n", shot_names[i]);
    }
}

int __wrap_network_frame(P2eWorld *w, unsigned buttons)
{
    const P2eNetPlay *play = network_play();
    P2eNetPartyClient *party = play->game.self;
    if (play->state == P2E_NETPLAY_PLAYING) photograph(w);
    /* Once, when the server has gone after the ending. */
    if (!dumped && play->state == P2E_NETPLAY_SERVER_GONE && party->game.var[RPG_V_PLACE] == RPG_ENDING) {
        dumped = 1;
        p2e_netparty_client_authority(party, w); /* compare what the server sent */
        printf("P2E nettest final\n");
        rpg_write_state(stdout, party->link.next_tick, w, &party->game);
        printf("P2E nettest end slot=%u loads=%u taken=%u stale=%u mismatched=%u\n",
               (unsigned)w->view_slot, (unsigned)party->loads, (unsigned)party->link.accepted,
               (unsigned)party->link.stale, (unsigned)party->link.mismatched);
        costs("match");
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
    static unsigned since, shown;
    const uint64_t gap = end - previous;
    const uint64_t period = graph_get_region() == GRAPH_MODE_PAL ? kBUSCLK / 50 : kBUSCLK * 1001ull / 60000;
    const int state = network_play()->state;
    const int connected = state == P2E_NETPLAY_WAITING || state == P2E_NETPLAY_PLAYING;
    /* A frame is one of the connection's when the one before it was too. */
    if (connected && connected_before && previous) {
        const uint64_t work = gap > s->vsync_ticks ? gap - s->vsync_ticks : 0;
        if (scene != shown) {
            ++cost.loads;
            if (gap > cost.worst_load) cost.worst_load = gap;
            printf("P2E nettest load frame=%u scene=%u gap_us=%u\n", frame, scene, us(gap));
        } else {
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
    }
    connected_before = connected;
    previous = end;
    shown = scene;
    __real_profile_frame(frame, scene, end, update, audio, draw, s, saving, dropped);
}
