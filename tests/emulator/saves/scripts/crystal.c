#include "p2e/game.h"
#include "p2e/save.h"
#include <stdio.h>

static void resume(P2eWorld *w, P2eScript *s)
{
    (void)s;
    p2e_request_load(w, 1);
}

static void new_game(P2eWorld *w, P2eScript *s, float dt)
{
    (void)dt;
    // Successful loads go straight to the saved scene.
    if (p2e_save_status(w) != P2E_SAVE_IDLE) p2e_load_scene(w, s->ref);
}

static void cave(P2eWorld *w, P2eScript *s)
{
    printf("Crystal cave scene=%u score=%d depth=%d\n", (unsigned)w->scene_entry,
           (int)p2e_var(w, 0), (int)p2e_var(w, 63));
    if (s->param[2]) s->state.i[0] = 17;
    if (s->param[0]) p2e_timer(w, s->entity, p2e_hash("collect"), 0.25f, 0);
}

static void snapshot(P2eWorld *w, P2eScript *s, float dt)
{
    uint32_t pooled;
    (void)dt;
    if (!s->param[2] || w->time >= 0.025f) return;
    pooled = p2e_find(w, p2e_hash("saved-pool"), P2E_NONE);
    printf("Snapshot position=%d state=%d pool=%d health=%u\n",
           (int)p2e_position(w, s->entity)[0], (int)s->state.i[0],
           p2e_enabled(w, pooled) ? (int)p2e_position(w, pooled)[0] : 0,
           (unsigned)p2e_health(w, s->entity));
}

static void collect(P2eWorld *w, P2eScript *s, const P2eEvent *event)
{
    if (event->name != p2e_hash("collect")) return;
    p2e_set_var(w, 0, p2e_var(w, 0) + (int)s->param[0]);
    p2e_set_var(w, 63, p2e_var(w, 63) + (int)s->param[1]);
    printf("Crystal timer score=%d depth=%d\n", (int)p2e_var(w, 0), (int)p2e_var(w, 63));
    if (s->param[2]) {
        const uint32_t pooled = p2e_spawn(w, p2e_hash("saved-pool"));
        if (pooled != P2E_NONE) p2e_position(w, pooled)[0] = 555;
        p2e_position(w, s->entity)[0] = 444;
        s->state.i[0] = 386;
        p2e_set_health(w, s->entity, 21);
    }
    p2e_request_save(w, 1);
}

P2E_REGISTER({.name = "resume", .start = resume, .update = new_game},
             {.name = "checkpoint", .start = cave, .update = snapshot, .event = collect});
