// Test ELF only. Plays the Lantern Keeper sample through GNU ld --wrap: the
// title menu is driven by pad input, and in the garden the player is put on each
// goal in turn, so the sample's own scripts, triggers, pool, keyframes, fades,
// scene changes and saves run on the console build. Walking there is covered on
// the desktop (reachability) and by the other 2D emulator cases.
#include "p2e/game.h"
#include "p2e/save.h"
#include <stdio.h>
#include <string.h>

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);

enum { LANTERN_1, LANTERN_2, LANTERN_3, WELL, EXIT, HOME, CHECK_GATE };

static const P2eScript *scripted(const P2eWorld *w, const char *name, int param)
{
    for (uint32_t i = 0; i < w->scene->section[P2E_SEC_SCRIPT].count; ++i) {
        const P2eScript *s = &w->scripts[i];
        if (s->behaviour < p2e_behaviour_count && !strcmp(p2e_behaviours[s->behaviour].name, name) &&
            (param < 0 || (int)s->param[0] == param))
            return s;
    }
    return NULL;
}

static int flies(const P2eWorld *w)
{
    int n = 0;
    for (uint32_t e = P2E_NONE; (e = p2e_find(w, p2e_hash("firefly"), e)) != P2E_NONE;) n += p2e_enabled(w, e);
    return n;
}

// Puts the player on a scripted entity; the step that follows makes contact.
static void visit(P2eWorld *w, const char *name, int param)
{
    const P2eScript *goal = scripted(w, name, param);
    float to[3], *player = p2e_position(w, p2e_player(w));
    if (!goal || !player) {
        printf("P2E demo missing %s\n", name);
        return;
    }
    p2e_world_position(w, goal->entity, to);
    player[0] = to[0];
    player[1] = to[1];
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    // Lanterns 1 and 2, save at the well, the third, then out through the gate.
    static const int route[] = {LANTERN_1, HOME, LANTERN_2, HOME, WELL, HOME, LANTERN_3, CHECK_GATE, EXIT};
    static unsigned step, at, frame;
    static int stage; // 0 title, 1 garden, 2 title again, 3 resumed, 4 done
    static float home[2], gate_y;
    P2eInput input = {0};
    (void)pad;
    ++frame;
    const int title = scripted(w, "menu", -1) != NULL;
    const int fading = w->fade > 0.0f || w->next_scene != P2E_NONE;

    if (stage == 0 && title && !fading && ++step == 30) input.buttons = P2E_PAD_CROSS;
    if (stage == 0 && !title) stage = 1, step = at = 0;

    if (stage == 1 && title) stage = 2, step = 0;
    if (stage == 1 && !fading && p2e_player(w) != P2E_NONE) {
        const P2eScript *gate = scripted(w, "gate", -1);
        if (!at && !step) {
            const float *p = p2e_position(w, p2e_player(w));
            home[0] = p[0], home[1] = p[1];
            gate_y = gate ? p2e_position(w, gate->entity)[1] : 0.0f;
        }
        if (at < sizeof route / sizeof *route && step++ % 90 == 0) {
            const int action = route[at++];
            if (action <= LANTERN_3) visit(w, "lantern", action - LANTERN_1);
            else if (action == WELL) visit(w, "well", -1);
            else if (action == EXIT) visit(w, "exit", -1);
            else if (action == HOME) {
                float *p = p2e_position(w, p2e_player(w));
                p[0] = home[0], p[1] = home[1];
            } else {
                printf("P2E demo gate rose=%d flies=%d\n",
                       gate ? (int)(gate_y - p2e_position(w, gate->entity)[1]) : -1, flies(w));
            }
            printf("P2E demo action=%d lit=%d save=%u frame=%u\n", action, (int)p2e_var(w, 0),
                   (unsigned)p2e_save_status(w), frame);
        }
    }

    if (stage == 2 && title && !fading && ++step == 60) {
        printf("P2E demo won=%d lit=%d\n", (int)p2e_var(w, 1), (int)p2e_var(w, 0));
        input.buttons = P2E_PAD_SQUARE; // load slot 0
    }
    if (stage == 2 && !title) stage = 3, step = 0;
    if (stage == 3 && !fading && ++step == 30) {
        printf("P2E demo resumed lit=%d won=%d\n", (int)p2e_var(w, 0), (int)p2e_var(w, 1));
        printf("P2E demo finished frame=%u\n", frame);
        stage = 4;
    }
    __real_p2e_world_update(w, dt, &input);
}
