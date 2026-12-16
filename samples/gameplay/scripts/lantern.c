/* Lantern Keeper: the behaviours of the gameplay sample (p2e/game.h).
 * Light the three lanterns, then leave through the gate. The well saves.
 *
 * Variables: 0 lanterns lit, 1 times won, 3..5 which lanterns are lit. */
#include <math.h>
#include "p2e/game.h"
#include "p2e/save.h"

enum { VAR_LIT = 0, VAR_WINS = 1, VAR_LANTERN = 3 };
#define LANTERNS 3

static int32_t lit(const P2eWorld *w) { return p2e_var(w, VAR_LIT); }

/* Shows the disabled entity tagged `tag` for a moment: a message. */
static void flash(P2eWorld *w, P2eScript *self, const char *tag)
{
    const uint32_t shown = p2e_spawn(w, p2e_hash(tag));
    if (shown == P2E_NONE) return;
    self->state.i[1] = (int32_t)shown;
    p2e_timer(w, self->entity, p2e_hash("hush"), 1.5f, 0);
}

static void hush(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == p2e_hash("hush")) p2e_despawn(w, (uint32_t)self->state.i[1]);
}

/* Title screen: the first menu item starts over, the second resumes the save.
 * `ref` is the garden. */
static void menu_update(P2eWorld *w, P2eScript *self, float dt)
{
    static const uint8_t highlight[4] = {255, 140, 40, 255};
    const uint32_t tag = p2e_hash("title-item");
    const uint32_t selected = p2e_menu_update(w, tag, highlight);
    (void)dt;
    if (selected == P2E_NONE) return;
    if (selected == p2e_find(w, tag, P2E_NONE)) {
        uint32_t i;
        p2e_set_var(w, VAR_LIT, 0);
        for (i = 0; i < LANTERNS; i++) p2e_set_var(w, VAR_LANTERN + i, 0);
        p2e_load_scene(w, self->ref);
    } else {
        p2e_request_load(w, 0);
    }
}

static void menu_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == P2E_EVENT_NOT_LOADED) flash(w, self, "nosave");
    hush(w, self, e);
}

/* param[0] is which lantern this is; `ref` the sound of lighting it. */
static void lantern_start(P2eWorld *w, P2eScript *self)
{
    if (p2e_var(w, VAR_LANTERN + (uint32_t)self->param[0])) p2e_set_clip(w, self->entity, P2E_CLIP_RUN);
}

static void lantern_contact(P2eWorld *w, P2eScript *self, int entered)
{
    const uint32_t var = VAR_LANTERN + (uint32_t)self->param[0];
    if (!entered || p2e_var(w, var)) return;
    p2e_set_var(w, var, 1);
    p2e_set_var(w, VAR_LIT, lit(w) + 1);
    p2e_set_clip(w, self->entity, P2E_CLIP_RUN);
    p2e_play_sound(w, self->ref);
    p2e_send(w, P2E_NONE, p2e_hash("lit"), lit(w));
}

/* The bars rise when the last lantern is lit; keyframes move them. */
static void gate_start(P2eWorld *w, P2eScript *self)
{
    if (lit(w) >= LANTERNS) p2e_play(w, self->entity);
}

static void gate_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name != p2e_hash("lit") || e->value < LANTERNS) return;
    p2e_play(w, self->entity);
    p2e_play_sound(w, self->ref);
}

/* The way out, behind the gate. `ref` is the title screen. */
static void exit_contact(P2eWorld *w, P2eScript *self, int entered)
{
    if (!entered) return;
    if (lit(w) < LANTERNS) {
        flash(w, self, "hint");
        return;
    }
    p2e_set_var(w, VAR_WINS, p2e_var(w, VAR_WINS) + 1);
    p2e_load_scene(w, self->ref);
}

/* The well: a checkpoint and save point. `ref` is its sound. */
static void well_contact(P2eWorld *w, P2eScript *self, int entered)
{
    if (!entered) return;
    p2e_checkpoint(w);
    p2e_request_save(w, 0);
    p2e_play_sound(w, self->ref);
}

static void well_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == P2E_EVENT_SAVED) flash(w, self, e->value == P2E_SAVE_OK ? "saved" : "nosave");
    hush(w, self, e);
}

/* Releases a firefly from the pool now and then. */
static void meadow_start(P2eWorld *w, P2eScript *self) { p2e_timer(w, self->entity, p2e_hash("release"), 0.4f, 1); }

static void meadow_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    uint32_t fly;
    float *at;
    if (e->name != p2e_hash("release")) return;
    fly = p2e_spawn(w, p2e_hash("firefly"));
    if (fly == P2E_NONE) return; /* the pool is all in the air */
    at = p2e_position(w, fly);
    self->state.i[0] = (self->state.i[0] + 1) % 7;
    at[0] = p2e_position(w, self->entity)[0] + (float)(self->state.i[0] * 37 % 7 - 3) * 40.0f;
    at[1] = p2e_position(w, self->entity)[1] + (float)(self->state.i[0] * 23 % 5 - 2) * 16.0f;
}

static void firefly_start(P2eWorld *w, P2eScript *self) { p2e_timer(w, self->entity, p2e_hash("fade"), 2.8f, 0); }

static void firefly_update(P2eWorld *w, P2eScript *self, float dt)
{
    float *at = p2e_position(w, self->entity);
    self->state.f[0] += dt;
    at[0] += sinf(self->state.f[0] * 3.0f) * 24.0f * dt;
    at[1] -= 20.0f * dt;
}

static void firefly_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == p2e_hash("fade")) p2e_despawn(w, self->entity);
}

P2E_REGISTER({.name = "menu", .update = menu_update, .event = menu_event},
             {.name = "lantern", .start = lantern_start, .contact = lantern_contact},
             {.name = "gate", .start = gate_start, .event = gate_event},
             {.name = "exit", .contact = exit_contact, .event = hush},
             {.name = "well", .contact = well_contact, .event = well_event},
             {.name = "meadow", .start = meadow_start, .event = meadow_event},
             {.name = "firefly", .start = firefly_start, .update = firefly_update, .event = firefly_event});
