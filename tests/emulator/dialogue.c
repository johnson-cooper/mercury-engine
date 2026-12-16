/* Inject the same input as the host and sample presents with the dialogue open. */
#include "replay.h"
#include "profile.h"
#include <timer.h>

static unsigned steps, frames, done;
static uint64_t submit_total, submit_max;

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __real_profile_frame(unsigned, unsigned, uint64_t, uint64_t, uint64_t, uint64_t, const RenderStats *, int, unsigned);

static unsigned us(uint64_t ticks)
{
    return (unsigned)(ticks * 1000000u / kBUSCLK);
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *physical_pad)
{
    const P2eInput input = dialogue_input(steps++);
    (void)physical_pad;
    __real_p2e_world_update(w, dt, &input);
    if (!done && steps >= DIALOGUE_REPLAY_STEPS) {
        char result[160];
        const int pass = dialogue_result(w, result, sizeof result);
        const P2eData *d = &w->pak->game_data;
        const unsigned bytes = sizeof *d->header + d->header->items * sizeof *d->items +
            d->header->quests * sizeof *d->quests + d->header->dialogues * sizeof *d->dialogues +
            d->header->nodes * sizeof *d->nodes + d->header->string_bytes;
        printf("P2E dialogue result %s\n", result);
        printf("P2E dialogue memory arena=%u game=%u pak_data=%u\n",
               (unsigned)p2e_world_memory(w->pak, w->scene_entry), (unsigned)sizeof(P2eGame), bytes);
        printf("P2E dialogue open frames=%u submit_avg_us=%u submit_max_us=%u\n",
               frames, frames ? us(submit_total / frames) : 0, us(submit_max));
        printf("P2E dialogue done pass=%d\n", pass);
        done = 1;
    }
}

void __wrap_profile_frame(unsigned frame, unsigned scene, uint64_t end, uint64_t update,
                          uint64_t audio, uint64_t draw, const RenderStats *s, int saving, unsigned dropped)
{
    if (steps >= 8 && steps < 65) {
        const uint64_t wait = s->vsync_ticks + s->finish_ticks;
        const uint64_t submit = draw > wait ? draw - wait : 0;
        ++frames;
        submit_total += submit;
        if (submit > submit_max) submit_max = submit;
    }
    __real_profile_frame(frame, scene, end, update, audio, draw, s, saving, dropped);
}
