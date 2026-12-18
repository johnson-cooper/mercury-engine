# Scripting examples by area

Every block on this page is a set of `static` callbacks you can paste into one file under
`scripts/`, after `#include "p2e/game.h"` and `#include "p2e/save.h"`. The blocks were joined into one translation unit
and compiled with MSVC's syntax check against `runtime/common/include`
(see [Verification](#verification)). They show the call and its common failure; for exact
signatures and header notes see the [scripting reference](scripting-reference.html). Limits come from
the [limits table](gameplay.html#limits).

Names travel as hashes: `p2e_hash("coin")` for tags, events, items, quests and dialogues. Never
compare strings in `update`.

## Input

`p2e_input` returns held state: `buttons` is a bit set of `P2E_PAD_*`, the sticks run -1 to 1
with +y down. `p2e_pressed` returns only buttons that went down this step.

```c
/* Held input moves a 2D entity (canvas pixels, +y down); a press jumps the score. */
static void mover_update(P2eWorld *w, P2eScript *self, float dt)
{
    const P2eInput *in = p2e_input(w);
    float *at = p2e_position(w, self->entity);
    if (!at) return;
    at[0] += in->left_x * 120.0f * dt;
    at[1] += in->left_y * 120.0f * dt;
    if (in->buttons & P2E_PAD_L1) at[0] -= 60.0f * dt;
    if (p2e_pressed(w) & P2E_PAD_CROSS)
        p2e_set_var(w, 1, p2e_var(w, 1) + 1);
}
```

Expected: the entity follows the stick or the keyboard mapping and variable 1 rises once per
Cross press, not per frame. Mistake: using `p2e_input` for a one-shot action, which repeats 60
times a second.

## Entities, tags and pools

```c
/* Pool: tag eight disabled bullets "bullet" (Hierarchy > Make a pool of 8). */
static void gun_update(P2eWorld *w, P2eScript *self, float dt)
{
    uint32_t shot;
    float *from, *to;
    (void)dt;
    if (!(p2e_pressed(w) & P2E_PAD_SQUARE)) return;
    shot = p2e_spawn(w, p2e_hash("bullet"));
    if (shot == P2E_NONE) return;            /* all eight are in flight */
    from = p2e_position(w, self->entity);
    to = p2e_position(w, shot);
    to[0] = from[0]; to[1] = from[1];
    p2e_timer(w, shot, p2e_hash("expire"), 1.5f, 0);
}

static void bullet_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == p2e_hash("expire")) p2e_despawn(w, self->entity);
}

/* Visit every entity tagged "lamp". */
static void lamps_start(P2eWorld *w, P2eScript *self)
{
    uint32_t lamp = P2E_NONE;
    int count = 0;
    (void)self;
    while ((lamp = p2e_find(w, p2e_hash("lamp"), lamp)) != P2E_NONE) count++;
    p2e_set_var(w, 2, count);
}
```

`p2e_spawn` enables the first disabled entity with the tag and returns `P2E_NONE` if the pool is
exhausted, so always test the result. A despawned entity may be spawned again with fresh state.
`p2e_find(w, tag, after)` walks matches; start with `P2E_NONE`.

## Contact, overlap and the player

```c
/* A trigger of kind "Script only": count entries and leave a checkpoint. */
static void zone_contact(P2eWorld *w, P2eScript *self, int entered)
{
    (void)self;
    if (!entered) return;
    p2e_checkpoint(w);                 /* respawn here until the scene restarts */
}

static void spikes_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)dt;
    if (p2e_overlap(w, self->entity, p2e_player(w))) p2e_hurt_player(w);
    if (p2e_touching(w, self->entity, p2e_hash("crate")) != P2E_NONE)
        p2e_set_var(w, 3, 1);
}
```

`p2e_overlap` and `p2e_touching` need triggers on both entities. `p2e_player` can be
`P2E_NONE` in a menu scene: out-of-range entities make calls do nothing.

## Events and timers

```c
static void clock_start(P2eWorld *w, P2eScript *self)
{
    p2e_timer(w, self->entity, p2e_hash("tick"), 1.0f, 1);   /* every second */
}

static void clock_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name != p2e_hash("tick")) return;
    p2e_set_var(w, 4, p2e_var(w, 4) + 1);
    if (p2e_var(w, 4) == 60) {
        p2e_cancel_timer(w, self->entity, p2e_hash("tick"));
        p2e_send(w, P2E_NONE, p2e_hash("minute"), 60);       /* to every script */
    }
}
```

At most 32 events wait and 32 timers exist per scene; overflow is counted in `dropped_events`.
An event sent from an `event` handler is delivered next step.

## Game variables, items, quests

```c
static void chest_contact(P2eWorld *w, P2eScript *self, int entered)
{
    uint32_t added;
    if (!entered || p2e_var(w, 5)) return;
    added = p2e_item_give(w, p2e_hash("potion"), 2);        /* returns what fit */
    if (added == 0) return;
    p2e_set_var(w, 5, 1);                                    /* remember: opened */
    if (p2e_quest_stage(w, p2e_hash("find_potion")) == 1)
        p2e_set_quest_stage(w, p2e_hash("find_potion"), 255);
}

static void drink_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)dt;
    if ((p2e_pressed(w) & P2E_PAD_TRIANGLE) &&
        p2e_item_take(w, p2e_hash("potion"), 1) == 1)
        p2e_heal(w, p2e_player(w), 10);
    (void)self;
}

static void gear_start(P2eWorld *w, P2eScript *self)
{
    uint32_t held;
    (void)self;
    p2e_equip(w, p2e_hash("sword"));
    if (p2e_equipped(w, P2E_SLOT_WEAPON, &held))
        p2e_set_var(w, 6, (int32_t)(held & 0x7fffffffu));
}
```

Items, quests and the item names must exist in **File > Game data...**; an unknown name returns
0 or `P2E_NONE` and changes nothing. `p2e_item_count` reads a quantity; `p2e_item_held(w, n,
&name)` enumerates the bag.

## Dialogue

```c
static void talker_contact(P2eWorld *w, P2eScript *self, int entered)
{
    if (entered && !p2e_dialogue_open(w))
        p2e_dialogue_start(w, self->entity, p2e_hash("innkeeper"));
}

static void talker_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)self; (void)dt;
    if (!p2e_dialogue_open(w)) return;
    if (p2e_dialogue_choices(w) > 0) {
        if (p2e_pressed(w) & P2E_PAD_CROSS) p2e_dialogue_choose(w, 0);
    } else if (p2e_pressed(w) & P2E_PAD_CROSS) {
        p2e_dialogue_advance(w);
    }
    if (p2e_pressed(w) & P2E_PAD_CIRCLE) p2e_dialogue_close(w);
}

static void talker_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    (void)w; (void)self;
    if (e->name == P2E_EVENT_DIALOGUE_END) p2e_set_var(w, 7, 1);
}
```

The line itself is shown by a **Text** component containing `{ds}` and `{dt}`; choices by `{d1}`
to `{d4}`. There is no built-in box.

## Menus

```c
static void menu_update(P2eWorld *w, P2eScript *self, float dt)
{
    static const uint8_t highlight[4] = {255, 220, 60, 255};
    uint32_t picked;
    (void)self; (void)dt;
    picked = p2e_menu_update(w, p2e_hash("item"), highlight);
    if (picked != P2E_NONE && p2e_has_tag(w, picked, p2e_hash("start")))
        p2e_load_scene(w, P2E_NONE);        /* restart the current scene */
}

static void menu_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    (void)self;
    if (e->name == P2E_EVENT_ACTIVATE) p2e_set_var(w, 8, (int32_t)e->target);
    (void)w;
}
```

Call `p2e_menu_update` once a step. It considers the first 32 enabled entities with the tag.

## Saves and scenes

```c
static void save_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)self; (void)dt;
    if (p2e_pressed(w) & P2E_PAD_START) p2e_request_save(w, 0);
    if (p2e_pressed(w) & P2E_PAD_SELECT) p2e_request_load(w, 0);
}

static void save_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    (void)self;
    if (e->name == P2E_EVENT_SAVED)
        p2e_set_var(w, 9, e->value == P2E_SAVE_OK ? 1 : -1);
    if (e->name == P2E_EVENT_NOT_LOADED)
        p2e_set_var(w, 9, -2);
    (void)w;
}
```

Slots run 0 to 2. A request runs after the step, so the result arrives as an event, not a return value.

## Sound

```c
static void horn_update(P2eWorld *w, P2eScript *self, float dt)
{
    static uint32_t engine;
    float at[3];
    (void)dt;
    if (p2e_pressed(w) & P2E_PAD_CIRCLE) p2e_play_sound_ex(w, self->ref, 0.8f, -0.5f, 200);
    p2e_world_position(w, self->entity, at);
    if (p2e_pressed(w) & P2E_PAD_L1) p2e_play_sound_at(w, self->ref, at, 300.0f, 120);
    if (p2e_pressed(w) & P2E_PAD_R1) engine = p2e_loop_sound(w, self->ref, 0.5f, 0.0f, 100);
    if (p2e_pressed(w) & P2E_PAD_UP) p2e_loop_set_pitch(w, engine, 1.5f);
    if (p2e_pressed(w) & P2E_PAD_DOWN) p2e_loop_stop(w, engine);
    p2e_set_effects_volume(w, 0.9f);
    p2e_set_music_volume(w, 0.6f);
}
```

(That `static` handle is for brevity; a handle belongs in `self->state` or a game variable like
the listening sample does, so Play restarts and saves behave.) Up to 8 sound requests are taken in a
frame, 16 effect voices play, and 8 loops can run per scene.

## Keyframes, sprite clips and particles

```c
static void door_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == p2e_hash("open") && !p2e_playing(w, self->entity)) p2e_play(w, self->entity);
    if (e->name == p2e_hash("halt")) p2e_stop(w, self->entity);
}

static void hero_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)dt;
    p2e_set_clip(w, self->entity, p2e_input(w)->buttons ? P2E_CLIP_RUN : P2E_NONE);
}

static void burst_contact(P2eWorld *w, P2eScript *self, int entered)
{
    if (entered) p2e_emit(w, self->entity, 24);          /* needs an emitter component */
}
```

## Skeletal animation

```c
static void actor_update(P2eWorld *w, P2eScript *self, float dt)
{
    float step[3];
    (void)dt;
    if (p2e_pressed(w) & P2E_PAD_CROSS) p2e_skin_play(w, self->entity, p2e_hash("attack"), 0.1f, 0);
    if (p2e_skin_finished(w, self->entity))
        p2e_skin_play(w, self->entity, p2e_hash("idle"), 0.2f, 1);
    p2e_skin_set_speed(w, self->entity, 1.0f);
    if (p2e_skin_root_motion(w, self->entity, step)) p2e_position(w, self->entity)[0] += step[0];
}
```

Clip names must be the names in the Skin component; `p2e_skin_play` returns 0 for an unknown one.

## Combat

```c
static void foe_start(P2eWorld *w, P2eScript *self) { p2e_set_health(w, self->entity, 30); }

static void foe_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == P2E_EVENT_DIED) p2e_despawn(w, self->entity);
    (void)w;
}

static void rifle_update(P2eWorld *w, P2eScript *self, float dt)
{
    float origin[3], dir[3];
    P2eShot shot;
    (void)dt; (void)self;
    if (!(p2e_pressed(w) & P2E_PAD_R1) || !p2e_aim(w, origin, dir)) return;
    if (p2e_hitscan(w, origin, dir, 40.0f, p2e_player(w), &shot) != P2E_QUERY_MISS)
        p2e_damage(w, shot.target, 10);
}
```

## Navigation

```c
static void chaser_update(P2eWorld *w, P2eScript *self, float dt)
{
    float from[3], to[3];
    P2ePathStatus s = p2e_path_status(w, self->entity);
    if (s == P2E_PATH_IDLE || s == P2E_PATH_NONE) {
        p2e_world_position(w, self->entity, from);
        p2e_world_position(w, p2e_player(w), to);
        p2e_path_request(w, self->entity, from, to);
    } else if (s == P2E_PATH_READY) {
        if (p2e_path_follow(w, self->entity, 3.0f, dt)) p2e_path_cancel(w, self->entity); /* 1: arrived */
    }
}
```

Only 8 entities hold a path at once (`P2E_PATH_FULL`). Re-request after a delay, not every step.

## Vehicles, sectors, queries

```c
static void car_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)dt;
    if (p2e_vehicle(w, self->entity))
        p2e_vehicle_drive(w, self->entity, 1.0f, 0.0f, p2e_input(w)->left_x, 0);
    if (p2e_vehicle_speed(w, self->entity) > 40.0f) p2e_set_var(w, 10, 1);
}

static void gate_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    (void)self;
    if (e->name == P2E_EVENT_LAP) p2e_set_var(w, 11, e->value);
    if (e->name == P2E_EVENT_FINISH) p2e_set_var(w, 12, e->value);
    if (e->name == P2E_EVENT_SECTOR_LOADED) p2e_set_var(w, 13, 1);
    (void)w;
}

static void probe_update(P2eWorld *w, P2eScript *self, float dt)
{
    float start[3] = {0, 2, 0}, dir[3] = {0, -1, 0};
    P2eQueryHit hit;
    P2eQueryFilter filter = {0};
    (void)dt; (void)self;
    filter.mask = P2E_QUERY_ALL;
    filter.min_normal_y = -1.0f;                  /* -1: no slope filtering */
    if (p2e_query_ray(w, start, dir, 10.0f, filter, &hit) != P2E_QUERY_MISS) p2e_set_var(w, 14, 1);
}

P2E_REGISTER(
    {.name = "mover", .update = mover_update},
    {.name = "gun", .update = gun_update},
    {.name = "bullet", .event = bullet_event},
    {.name = "lamps", .start = lamps_start},
    {.name = "zone", .contact = zone_contact},
    {.name = "spikes", .update = spikes_update},
    {.name = "clock", .start = clock_start, .event = clock_event},
    {.name = "chest", .contact = chest_contact},
    {.name = "drink", .update = drink_update},
    {.name = "gear", .start = gear_start},
    {.name = "talker", .contact = talker_contact, .update = talker_update, .event = talker_event},
    {.name = "menu", .update = menu_update, .event = menu_event},
    {.name = "save", .update = save_update, .event = save_event},
    {.name = "horn", .update = horn_update},
    {.name = "door", .event = door_event},
    {.name = "hero", .update = hero_update},
    {.name = "burst", .contact = burst_contact},
    {.name = "actor", .update = actor_update},
    {.name = "foe", .start = foe_start, .event = foe_event},
    {.name = "rifle", .update = rifle_update},
    {.name = "chaser", .update = chaser_update},
    {.name = "car", .update = car_update},
    {.name = "gate", .event = gate_event},
    {.name = "probe", .update = probe_update});
```

## Verification

The blocks above were concatenated into one file after `#include "p2e/game.h"`, `#include "p2e/save.h"` and `#include <math.h>` and compiled with
MSVC 14.44 (`cl /std:c11 /W3 /Zs /I runtime/common/include`): no errors or warnings, exit 0. The first attempt found four mistakes
that were fixed here (a missing include, a wrong struct member, a wrong enum name and a wrong filter field), which is why the check matters.
This is a syntax and type check on the host. The callbacks were not run in Play, and calls that need authored data (items, dialogue, a Skin,
an emitter) were not executed.
