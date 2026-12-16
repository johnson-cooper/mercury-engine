/* Test ELF only, through GNU ld --wrap. Runs the mixer check's scripted
 * sequence in the game's own loop, prints every voice the console chooses with
 * the registers it should get, reads the SPU2 registers back at each checkpoint
 * and measures what the audio step costs the EE. mixer.mjs compares. */
#include "mixer_replay.h"
#include "audio.h"
#include "profile.h"
#include <timer.h>

static unsigned steps, waiting;
static unsigned updates, mixing, frames;
static uint64_t update_cycles, update_max, mixing_cycles, audio_ticks, audio_max;
static uint64_t printing; /* this frame, inside the audio step: not its cost */

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
P2eMix __real_p2e_mixer_update(P2eMixer *, P2eWorld *);
void __real_profile_frame(unsigned, unsigned, uint64_t, uint64_t, uint64_t, uint64_t, const RenderStats *, int, unsigned);
P2eMix __wrap_p2e_mixer_update(P2eMixer *, P2eWorld *);

static inline uint32_t cycles(void)
{
    uint32_t count;
    __asm__ volatile("sync.p\n\tmfc0 %0, $9" : "=r"(count));
    return count;
}

static void line(const char *text) { printf("P2E mix: %s\n", text); }

static void registers(void)
{
    AudioStatus status;
    uint16_t volume[P2E_VOICES][2];
    if (!audio_status(&status)) return; /* a sample is on its way: the next step */
    for (unsigned v = 0; v < P2E_VOICES; v++) {
        volume[v][0] = status.volume[v].left;
        volume[v][1] = status.volume[v].right;
    }
    mix_registers(waiting, (const uint16_t (*)[2])volume, line);
    waiting = 0;
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    __real_p2e_world_update(w, dt, pad);
    if (steps > MIX_REPLAY_STEPS) return;
    mix_script(w, ++steps);
    if (mix_checkpoint(steps)) waiting = steps;
    if (waiting) registers();
    if (steps == MIX_REPLAY_STEPS) {
        printf("P2E mix cost updates=%u update_avg_cycles=%u update_max_cycles=%u "
               "mixing_updates=%u mixing_avg_cycles=%u frames=%u audio_avg_us=%u audio_max_us=%u\n",
               updates, updates ? (unsigned)(update_cycles / updates) : 0, (unsigned)update_max,
               mixing, mixing ? (unsigned)(mixing_cycles / mixing) : 0, frames,
               frames ? (unsigned)(audio_ticks * 1000000u / kBUSCLK / frames) : 0,
               (unsigned)(audio_max * 1000000u / kBUSCLK));
        printf("P2E mix done\n");
        steps++;
    }
}

P2eMix __wrap_p2e_mixer_update(P2eMixer *m, P2eWorld *w)
{
    const uint32_t start = cycles();
    const P2eMix mix = __real_p2e_mixer_update(m, w);
    const uint32_t took = cycles() - start;
    ++updates;
    update_cycles += took;
    if (took > update_max) update_max = took;
    if (mix.levels) {
        ++mixing;
        mixing_cycles += took;
    }
    const uint64_t before = GetTimerSystemTime();
    mix_report(w, m, mix, line);
    printing += GetTimerSystemTime() - before;
    return mix;
}

/* `audio` is the whole audio step: mixing, levels and the call to the IOP; the
 * printing above is taken out of it. */
void __wrap_profile_frame(unsigned frame, unsigned scene, uint64_t end, uint64_t update,
                          uint64_t audio, uint64_t draw, const RenderStats *s, int saving, unsigned dropped)
{
    if (steps && steps <= MIX_REPLAY_STEPS) {
        const uint64_t cost = audio > printing ? audio - printing : 0;
        ++frames;
        audio_ticks += cost;
        if (cost > audio_max) audio_max = cost;
    }
    printing = 0;
    __real_profile_frame(frame, scene, end, update, audio, draw, s, saving, dropped);
}
