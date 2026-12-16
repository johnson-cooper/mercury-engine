/* Test behaviours only (M-040), built into the console ELF and into the host half
 * of tests/emulator/anim.mjs (tests/unit/anim_dump.c), so that both make the same
 * calls in the same steps and print the same lines.
 *
 * "anim-driver" plays clips on the entities tagged "anim-hero" and "anim-runner",
 * moves the runner by its root motion and prints where the entities tagged
 * "anim-held" are drawn. "anim-hero" prints the events it gets. With a nonzero
 * first parameter both stay quiet, for the cost scenes. */
#include "p2e/game.h"
#include <stdio.h>
#include <string.h>

static unsigned step, delivered; /* counted by the driver; events of the cost scenes */

static unsigned bits(float value)
{
    uint32_t out;
    memcpy(&out, &value, sizeof out);
    return (unsigned)out;
}

static void play(P2eWorld *w, uint32_t entity, const char *clip, float blend, int loop)
{
    if (!p2e_skin_play(w, entity, p2e_hash(clip), blend, loop)) printf("P2E ERROR anim play %s\n", clip);
}

static void follow(P2eWorld *w, uint32_t entity, float out[3])
{
    float *position = p2e_position(w, entity);
    int k;
    p2e_skin_root_motion(w, entity, out);
    for (k = 0; k < 3; k++) position[k] += out[k];
}

static void driver_update(P2eWorld *w, P2eScript *self, float dt)
{
    float moved[3];
    uint32_t hero, runner, e;
    (void)dt;
    ++step;
    if (self->param[0] != 0) { /* cost: every character uses what it has */
        for (e = P2E_NONE; (e = p2e_find(w, p2e_hash("anim-hero"), e)) != P2E_NONE;) follow(w, e, moved);
        if (step == 480) printf("P2E anim bench-events %u\n", delivered);
        if (step == 180) delivered = 0;
        return;
    }
    /* The indices are kept: a despawned entity is not found by its tag. */
    if (step == 1) {
        self->state.i[0] = (int32_t)p2e_find(w, p2e_hash("anim-hero"), P2E_NONE);
        self->state.i[1] = (int32_t)p2e_find(w, p2e_hash("anim-runner"), P2E_NONE);
    }
    hero = (uint32_t)self->state.i[0];
    runner = (uint32_t)self->state.i[1];
    switch (step) {
    case 130: play(w, hero, "wave", 0.5f, 0); break; /* after idle has been round once */
    case 120: play(w, runner, "sprint", 0.5f, 1); break;
    case 240: play(w, hero, "walk", 0.3f, 1); break;
    case 250: p2e_rotate(w, runner, 1, 1.0f); break;
    case 270: p2e_skin_set_speed(w, hero, 1.7f); break;
    case 300: play(w, runner, "stride", 0.4f, 1); break;
    case 330: p2e_skin_set_speed(w, hero, 0); break;
    case 345: p2e_skin_set_speed(w, hero, 0.35f); break;
    case 400:
        p2e_skin_set_speed(w, hero, 1);
        play(w, hero, "idle", 1.0f, 1);
        break;
    case 430: play(w, hero, "walk", 0, 1); break;
    case 450: p2e_skin_set_speed(w, runner, 2.3f); break;
    case 480: p2e_despawn(w, hero); break;
    case 500: p2e_activate(w, hero); break;
    default: break;
    }
    if (step > 600) return;
    follow(w, runner, moved);
    printf("P2E anim motion %u %08x %08x %08x\n", step, bits(moved[0]), bits(moved[1]), bits(moved[2]));
    if (step % 10u == 0) {
        for (e = P2E_NONE; (e = p2e_find(w, p2e_hash("anim-held"), e)) != P2E_NONE;) {
            const float *m = w->matrices[e].m;
            printf("P2E anim matrix %u %u %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n", step,
                   (unsigned)e, bits(m[0]), bits(m[1]), bits(m[2]), bits(m[4]), bits(m[5]), bits(m[6]), bits(m[8]),
                   bits(m[9]), bits(m[10]), bits(m[12]), bits(m[13]), bits(m[14]));
        }
    }
    if (step == 600) printf("P2E anim done dropped=%u\n", (unsigned)w->dropped_events);
}

static void hero_event(P2eWorld *w, P2eScript *self, const P2eEvent *event)
{
    (void)w;
    if (self->param[0] != 0) ++delivered;
    else if (step < 600)
        printf("P2E anim event %u %u %08x\n", step, (unsigned)self->entity, (unsigned)event->name);
}

P2E_REGISTER({"anim-driver", NULL, driver_update, NULL, NULL, NULL, 0},
             {"anim-hero", NULL, NULL, NULL, hero_event, NULL, 0});
