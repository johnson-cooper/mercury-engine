/* Behaviours of the golden fixture. The headless test compiles this file against
 * p2e/game.h, so a change that breaks old project scripts shows up there.
 *
 * Variables: 0 counter updates, 1 timer ticks, 2 zone entries, 3 zone exits,
 * 4 shots fired, 5 shots gone, 6 shots refused. */
#include "p2e/game.h"

static void add(P2eWorld *w, uint32_t index) { p2e_set_var(w, index, p2e_var(w, index) + 1); }

static void counter_start(P2eWorld *w, P2eScript *self)
{
    p2e_timer(w, self->entity, p2e_hash("tick"), self->param[0], 1);
}

static void counter_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)self;
    (void)dt;
    add(w, 0);
}

static void counter_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    (void)self;
    if (e->name == p2e_hash("tick")) add(w, 1);
}

static void zone_contact(P2eWorld *w, P2eScript *self, int entered)
{
    (void)self;
    add(w, entered ? 2u : 3u);
}

static void bob_update(P2eWorld *w, P2eScript *self, float dt)
{
    float *position = p2e_position(w, self->entity);
    self->state.f[0] += dt;
    if (self->state.f[0] > 2.0f) self->state.f[0] -= 2.0f;
    position[1] += (self->state.f[0] < 1.0f ? self->param[0] : -self->param[0]) * dt * 0.25f;
    p2e_rotate(w, self->entity, 1, dt);
}

static void gun_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)self;
    (void)dt;
    if (p2e_pressed(w) & P2E_PAD_TRIANGLE)
        add(w, p2e_spawn(w, p2e_hash("shot")) == P2E_NONE ? 6u : 4u);
}

static void shot_start(P2eWorld *w, P2eScript *self) { p2e_timer(w, self->entity, p2e_hash("gone"), 0.5f, 0); }

static void shot_update(P2eWorld *w, P2eScript *self, float dt)
{
    p2e_position(w, self->entity)[2] -= self->param[0] * dt;
}

static void shot_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name != p2e_hash("gone")) return;
    add(w, 5);
    p2e_despawn(w, self->entity);
}

P2E_REGISTER({"golden_counter", counter_start, counter_update, NULL, counter_event, NULL},
             {"golden_zone", NULL, NULL, zone_contact, NULL, NULL},
             {"golden_bob", NULL, bob_update, NULL, NULL, NULL},
             {"golden_gun", NULL, gun_update, NULL, NULL, NULL},
             {"golden_shot", shot_start, shot_update, NULL, shot_event, NULL});
