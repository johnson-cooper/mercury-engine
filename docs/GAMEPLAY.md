# Gameplay programming

Gameplay is written in C99 against [`p2e/game.h`](../runtime/common/include/p2e/game.h). The
same files run in the editor's Play mode and in the PS2 game. There is no Lua
([why](research/scripting.md)) and no visual scripting.

The working example is **Lantern Keeper**: in the editor choose **Scripted 2D game (sample)**, or

```text
p2cook new <folder> <name> gameplay
```

Its source is [`samples/gameplay/scripts/lantern.c`](../samples/gameplay/scripts/lantern.c).

## A first behaviour

Put a file in the project's `scripts/` folder:

```c
#include "p2e/game.h"

static void coin_contact(P2eWorld *w, P2eScript *self, int entered)
{
    if (!entered) return;
    p2e_set_var(w, 0, p2e_var(w, 0) + (int32_t)self->param[0]);
    p2e_play_sound(w, self->ref);
    p2e_despawn(w, self->entity);
}

P2E_REGISTER({.name = "coin", .contact = coin_contact});
```

`P2E_REGISTER` appears once in the whole project, listing every behaviour. In the inspector add a
**Script** component with behaviour `coin`, up to four numbers (`param`) and at most one
reference: an entity, a scene or a sound (`ref`). For `contact`, also add a **Trigger** of kind
**Script only** (the other trigger kinds call `contact` too, besides doing their own job).

Show a variable in any Text component with `{v0}` to `{v255}`, or show transient runtime UI data
with `{ui:<key>}` without spending persistent variables.

## Lifecycle

| Callback | Called |
|---|---|
| `start` | Once, when the entity is first enabled |
| `contact` | The player entered (`1`) or left (`0`) the entity's trigger |
| `update` | Every step, 60 times a second (`dt` is 1/60) |
| `event` | For each event sent to this entity, or to everyone |
| `destroy` | When `p2e_despawn` disables the entity |

In a step: `start`, `contact`, `update`, then `event`. Disabled entities are not called.
Something sent from an `event` handler arrives in the next step. A scene change destroys every
script without calling `destroy`.

## What scripts can do

- **State**: `self->state` is 64 bytes per scripted entity, zero at scene start and after a
  spawn. `p2e_var`/`p2e_set_var` are 256 integers that survive scene changes and are saved, as do
  [items, equipment and quest stages](#items-quests-and-dialogue). Transient HUD and menu display
  values belong in [runtime UI bindings](#runtime-ui-bindings-and-panels) (`p2e_ui_*`) instead of
  persistent variables.
  Do not keep state in C globals or `static` variables: the editor does not reset them when
  Play starts again, and a save does not include them.
- **Input**: `p2e_input` (held buttons and sticks), `p2e_pressed` (went down this step).
- **Entities**: position, rotation, tags (`p2e_find`), overlap between triggers, the player,
  checkpoints.
- **Spawning**: a scene's entities are fixed when it is cooked. Give several disabled entities
  one tag, then `p2e_spawn(w, p2e_hash("tag"))` enables one and `p2e_despawn` returns it. The
  hierarchy's **Make a pool of 8** creates them.
- **Events and timers**: `p2e_send`, `p2e_timer`, `p2e_cancel_timer`.
- **Scenes**: `p2e_load_scene` with a scene reference. A scene's **Fade** setting fades out and in.
- **Presentation**: [sounds](#sound), keyframe animations, sprite sheet clips,
  [skeletal animation](#skeletal-animation), [particles](#particles),
  [marks on surfaces](#marks-on-surfaces).

## Sound

One voice plays the scene's music and 16 play effects. The same code chooses the voices in desktop
Play and on the PS2.

```c
p2e_play_sound(w, self->ref);                         /* volume 1, centred, priority 128 */
p2e_play_sound_ex(w, self->ref, 0.5f, -1.0f, 200);    /* half volume, hard left, important */

float at[3];
p2e_world_position(w, self->entity, at);
p2e_play_sound_at(w, self->ref, at, 12.0f, 128);      /* heard within 12 units */

p2e_set_effects_volume(w, 0.8f);                      /* both 0 to 1 */
p2e_set_music_volume(w, 0.3f);

uint32_t wind = p2e_loop_sound(w, self->ref, 0.4f, 0.0f, 50);    /* repeats until stopped */
uint32_t hum = p2e_loop_sound_at(w, self->ref, at, 12.0f, 150);  /* follows a position */
```

| What | Rule |
|---|---|
| Volume, pan, priority | 0 to 1, -1 (left) to 1 (right), 0 to 255 (higher matters more). Out of range is clamped. A volume, pan, position or range that is not a number drops the request |
| Pan | The far side fades: at -0.5 the left is full and the right half |
| Looping sounds | A one-shot request for music or for a sound with **Loops** on does nothing: see [Loops](#loops) |
| Requests in a frame | 8. When full, one of higher priority replaces the latest queued one of the lowest; any other is dropped |
| Voices | A free one, the one started longest ago first. With none free, the one of lowest priority, the oldest among equals; if its priority is higher than the new sound's, the new sound is dropped. A loop's voice can be taken in the same way |
| When a voice is free | After the sample's length in game steps, so a choice never depends on the sound hardware |
| Volumes | Kept across scene changes and applied to what is already playing. Not saved: a script that offers a setting keeps it in a variable and sets it again |

**Positions.** In a scene seen through a camera, the listener is that camera: the volume falls in
a straight line to nothing at the range, and the pan follows the camera's right axis (the side
part of the direction to the source). Within one unit the pan eases to the centre. In a scene
without a camera, positions are canvas pixels (give z as 0) and the listener is the centre of the
screen: the pan is hard left or right from 320 pixels to the side. At the range and beyond
nothing is played. A one-shot's volume and pan are fixed when it starts and do not follow the
source; a loop's do.

### Loops

An engine, a waterfall or an alarm that lasts as long as something does. Select the sound in the
Assets panel and tick **Loops** in the Inspector, then start it from a script. A loop is kept in
sound memory and may be at most 256 KiB cooked (about 40 s of mono at 11 kHz, 20 s at 22 kHz).
For a repeat without a click, make the WAV's length a multiple of 28 samples and have its end run
into its start; see [ASSET_PIPELINE.md](ASSET_PIPELINE.md#sounds).

```c
/* A machine that hums where it stands, higher when it works hard. */
static void machine_start(P2eWorld *w, P2eScript *self)
{
    float at[3];
    p2e_world_position(w, self->entity, at);
    self->state.i[0] = (int32_t)p2e_loop_sound_at(w, self->ref, at, 12.0f, 150);
}

static void machine_update(P2eWorld *w, P2eScript *self, float dt)
{
    const uint32_t hum = (uint32_t)self->state.i[0];
    float at[3];
    (void)dt;
    p2e_world_position(w, self->entity, at);
    p2e_loop_set_position(w, hum, at);
    p2e_loop_set_pitch(w, hum, 1.0f + 0.5f * self->param[0]);
}

static void machine_destroy(P2eWorld *w, P2eScript *self)
{
    p2e_loop_stop(w, (uint32_t)self->state.i[0]);
}
```

| Call | Effect |
|---|---|
| `p2e_loop_sound(w, sound, volume, pan, priority)` | Starts a loop. Returns its handle, or 0 |
| `p2e_loop_sound_at(w, sound, position, range, priority)` | Starts a positional loop. Returns its handle, or 0 |
| `p2e_loop_set_level(w, loop, volume, pan)` | A loop that is not positional |
| `p2e_loop_set_position(w, loop, position)` | A positional loop |
| `p2e_loop_set_pitch(w, loop, pitch)` | 0.5 to 2 times the sound's rate |
| `p2e_loop_stop(w, loop)` | Stops it and frees its voice |

- **At most 8 loops** a scene. Another start returns 0, as does a sound without **Loops**, a value
  that is not a number, or a range of 0 or less.
- **A handle** that is 0, stopped or from an earlier scene does nothing, so a script need not check
  one. Handles are not saved or replicated: do not keep one in a variable that a save holds; start
  the loop again after a load.
- **Despawning the entity does not stop its loop.** Stop it in `destroy`, as above.
- **Voices.** A loop takes one of the 16 effect voices: a free one, or one of strictly lower
  priority, so loops of equal priority do not take turns. Without one it keeps its handle and
  starts from the beginning when a voice comes free; waiting loops are served by priority, then
  age. A one-shot takes a loop's voice by the same rule as any other voice.
- **Positions.** A positional loop's volume and pan follow its position and the listener in every
  frame. Beyond its range it is silent but keeps its voice.
- **Effects volume** applies to loops.
- **Scene changes,** restarts included, stop every loop. Start it again in the new scene. During a
  scene's fade out the loops still sound.

### Music between scenes

Music belongs to the scene. When a script or trigger loads a scene with **different** music, the
old music fades out over the old scene's **Fade (s)**, with the picture, and the new music fades in
over the new scene's. The first scene's music fades in the same way. A Fade of 0 switches at once,
and two scenes with the same music play straight through. The fade multiplies the music volume. It
is not a crossfade: one tune ends before the next starts.

There are no crossfades, script-chosen music within a scene, handles for one-shot effects or
reverb. To hear the rules, play the [listening check](../samples/listening/README.md).

## Combat

Health, damage and a hitscan ray are built in. Weapons, fire rates, ammunition and projectiles
are scripts: ammunition is a game variable, and a pickup is a **Script only** trigger whose
`contact` adds to it.

```c
#include "p2e/game.h"

static void enemy_start(P2eWorld *w, P2eScript *self) { p2e_set_health(w, self->entity, 100); }

static void enemy_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == P2E_EVENT_DIED) p2e_despawn(w, self->entity);
}

// On the player. Variable 0 is the ammunition.
static void gun_update(P2eWorld *w, P2eScript *self, float dt)
{
    float eye[3], look[3];
    P2eShot shot;
    (void)dt;
    if (!(p2e_pressed(w) & P2E_PAD_R1) || p2e_var(w, 0) <= 0 || !p2e_aim(w, eye, look)) return;
    p2e_set_var(w, 0, p2e_var(w, 0) - 1);
    if (p2e_hitscan(w, eye, look, 50.0f, self->entity, &shot) == P2E_QUERY_HIT && shot.target != P2E_NONE)
        p2e_damage(w, shot.target, 40);
}

P2E_REGISTER({.name = "enemy", .start = enemy_start, .event = enemy_event}, {.name = "gun", .update = gun_update});
```

**Health.** An entity is a target once `p2e_set_health` gives it a maximum (up to 65535). Read it
with `p2e_health` and `p2e_health_max`, restore it with `p2e_heal`, which does nothing to the dead.
`p2e_damage` returns what is left and ignores disabled, dead and non-target entities. It sends
`P2E_EVENT_DAMAGED` (value: the health removed) to the entity, then `P2E_EVENT_DIED` once. Nothing
is removed for you. Events can be lost when the queue is full, so a script that must not miss a
death also checks `p2e_health`. `p2e_activate` and `p2e_spawn` refill to the maximum; a scene
change or restart clears health, and it is not saved.

**What a shot can hit.** A target needs a box: a **Trigger** (Script only is the usual kind), or a
box **Collider** on an entity with a script or mover, which also blocks the player. A mesh collider
is level geometry, never a target. `p2e_hitscan` returns the nearest of the level's triangles,
moving boxes and the triggers of living, enabled targets. A dead target's box collider still stops
shots. Pass the shooter as `ignore`. `shot.target` is `P2E_NONE` for geometry. On an exact tie a
target wins over geometry, then the lower entity number.

`p2e_hitscan` uses the boxes where the last transform update left them: an entity moved or
spawned in this step is hit at its new place from the next step. A despawned one is gone at once.
`p2e_aim` gives the first-person eye and look direction, and returns 0 in other scenes.

In PCSX2, in a level of 2,700 collision triangles with 32 targets, a shot from the middle took
0.17 ms on average and one that crossed the whole level 0.27 ms; the worst was 0.42 ms. These are
emulator figures without cache effects, not console ones.

## Navigation

Turn on **Navigation grid** in the scene's settings to let scripts find their way round a
first-person level. The cooker samples the static collision in cells of 0.5 units, doubled until
the level fits in 128 by 128, and floods them from the player start with the player's radius,
height and step height and the movement's slope limit. What the player cannot walk from there is
not in the grid, and there are no jumps or drops.

- One floor at each place. Under a bridge or in a building with storeys, only the floor the flood
  reaches first has paths, and the cook warns about it.
- Static collision only. Doors, lifts and other moving boxes are not in the grid.
- The level may be at most 512 units across, with floors within 327 units of height zero.

```c
#include "p2e/game.h"

// param[0]: speed. Walks to the player, asking again twice a second.
static void follower_update(P2eWorld *w, P2eScript *self, float dt)
{
    self->state.f[0] -= dt;
    if (self->state.f[0] <= 0.0f && p2e_path_status(w, self->entity) != P2E_PATH_PENDING) {
        p2e_path_request(w, self->entity, p2e_position(w, self->entity), p2e_position(w, p2e_player(w)));
        self->state.f[0] = 0.5f;
    }
    p2e_path_follow(w, self->entity, self->param[0], dt);
}

P2E_REGISTER({.name = "follower", .update = follower_update});
```

**Asking.** A path belongs to an entity, one each. `p2e_path_request` returns
`P2E_PATH_PENDING` if it takes the request. Otherwise nothing changes: `P2E_PATH_BUSY` (that
entity's earlier request is unanswered), `P2E_PATH_FULL` (8 other entities hold a path) or
`P2E_PATH_UNAVAILABLE` (no grid, a disabled entity or a point that is not a number).

**The answer** comes from `p2e_path_status` in a later step: `P2E_PATH_READY`; `P2E_PATH_NONE`
(an end is not near walkable floor, or nothing joins them); `P2E_PATH_OPEN_LIMIT` (the search
needed more than 4096 open entries); or `P2E_PATH_LENGTH_LIMIT` (more than 64 turns). Requests
are searched in order, one at a time, 128 expansions a step, so a long search takes several steps
and holds up the ones behind it. Heights are ignored when asking.

**Using it.** `p2e_path_follow` moves the entity one step along its path, keeping its height above
the floor, and returns 1 at the end. It moves positions only, so the entity must have no parent,
and nothing but the path keeps it out of walls. In the step a new path is asked for it goes on
along the earlier one; if the search takes longer it waits for the answer, since the new path
starts where it was asked from. `p2e_path_count` and `p2e_path_waypoint` read the turns for your
own movement. A path holds one of the 8 places until `p2e_path_cancel`, or until its entity is
despawned, disabled or activated again.

For sight, test `p2e_query_segment` from the looker's eye to the target's. The scripted enemy in
`tests/unit/core/enemy` patrols, chases what it sees and gives up after losing it.

**Cost.** A grid takes 3 bytes a cell in the pack and 5 bytes a cell of the scene arena, plus
34 KiB: about 42 KiB for a 20 by 20 level and 114 KiB for the largest grid. In PCSX2 the slowest
step of a search took 0.66 ms, and finding that there is no way across the largest grid took 222
steps (3.7 seconds). These are emulator figures without cache effects, not console ones.

## Menu focus

Give menu items a common tag and call `p2e_menu_update(w, tag, highlight)`
once per step from a controller's update callback. It considers the first
`P2E_MENU_ITEMS` (32) enabled matches in entity order. If it needs to pick a
new focus, it starts at the topmost item, then breaks ties by leftmost position
and lowest entity index. Navigation uses world x/y, with y increasing down the
canvas. A d-pad edge picks the candidate with the smallest distance along the
direction plus twice the distance across it. With no candidate in that direction,
it wraps to the farthest item on the opposite side along the movement axis.
Equal candidates favor the lower entity index. Simultaneous edges use Up,
Down, Left, Right priority.

CROSS queues `P2E_EVENT_ACTIVATE` with value 0 for the focused entity and
returns that entity. A d-pad move takes precedence over CROSS in the same
step, and a step without activation returns `P2E_NONE`. Read the current item
with `p2e_focused(w)`, or set it directly with `p2e_set_focus(w, entity)`.
`p2e_ui_menu_update(w, tag, highlight)` wraps `p2e_menu_update` and remembers
the last focused item per tag (up to `P2E_UI_FOCUS_SLOTS = 16` tags) so
reopening a hidden menu or switching panels restores focus. Call
`p2e_ui_clear_focus(w, tag)` to release one remembered focus slot (or `0` to
clear all). In multi-column layouts, wrapping off an edge stays in the closest
column or row. The highlight RGBA tints both focused Text entities and focused
Sprite entities.

## Runtime UI bindings and panels

Keep transient HUD and menu presentation data out of persistent save variables by
using the bounded `P2eUi` table in each world (never saved, zero heap allocation,
`23,968` bytes / `23.41 KiB` out of the `512 KiB` scene arena):

- **Bindings (`P2E_UI_BINDINGS = 256`, 63-byte text strings):** `p2e_ui_set_int`,
  `p2e_ui_set_float`, `p2e_ui_set_text`, and `p2e_ui_set_progress` (plus pre-hashed
  `*_id` variants using `p2e_hash`). Backed by a fixed 512-bucket open-addressing
  hash index table (<= 50% load factor, backward-shift deletion with zero
  tombstones) so lookups, updates, and removals stay O(1) even when all 256 slots
  are active. Unchanged writes are no-ops; values are formatted once on change and
  rendered by `{ui:<key>}` tokens in any Text entity. For TrueType fonts, the
  cooker automatically includes printable ASCII (`32..126`) whenever a text
  contains `{ui:...}`.
- **Binding lifecycle and groups:** reclaim unused slots with
  `p2e_ui_remove_binding(w, "key")` / `p2e_ui_remove_binding_id(w, id)` or clear a
  whole menu's bindings at once with `p2e_ui_clear_group(w, "group")` /
  `p2e_ui_clear_group_id(w, id)`. String-keyed setters automatically tag dotted
  keys (`"group.field"`) with `p2e_hash("group")`; for undotted or `*_id` keys,
  bracket creation with `p2e_ui_set_group(w, "group")` and `p2e_ui_set_group(w, NULL)`.
  Inspect occupancy with `p2e_ui_has_binding` / `p2e_ui_binding_count`. Removed
  keys render as empty strings (`""`), leave persistent `p2e_var` slots untouched,
  and automatically re-sync linked progress bars if the key is created again.
- **Progress bars (`P2E_UI_BARS = 32`):** `p2e_ui_bind_bar(w, sprite, "key")` binds a
  2D `SpriteRenderer` entity to a progress key (`[0, 1]`), scaling it horizontally from
  its authored left edge whenever that key changes (`p2e_ui_set_bar` updates directly).
  Rebinding an already-bound sprite updates it in place without duplicating slots;
  `p2e_ui_unbind_bar(w, sprite)` reclaims the slot. Hidden bars emit zero draw calls.
- **Non-destructive panel visibility:** `p2e_set_visible(w, entity, visible)` and
  `p2e_ui_set_panel_visible(w, "tag", visible)` show or hide a panel and all its visual
  children without resetting transforms, child visibility flags, or script `self->state`,
  and without calling `destroy`. Hidden panels skip rendering and menu focus.
- **Player input suppression:** `p2e_set_player_control(w, 0)` pauses 2D/FPS player
  movement, jumping, and triggers while keeping the player entity and its 3D camera
  active behind an open HUD menu (`p2e_set_player_control(w, 1)` resumes immediately).
  In desktop Play mode on FPS scenes, Arrow/WASD keys automatically act as D-pad menu
  inputs while player control is paused.
- **Scene transitions and Global HUDs:** `P2eUi` lives in `P2eWorld`'s arena and is
  cleanly reset on every scene load (`p2e_world_init`), so stale entity indices from a
  previous scene can never leak into bars or focus slots. Persistent state stays in
  `p2e_var` (`0..255`), and Global HUD controller scripts repopulate transient HUD
  bindings and bar links in their `start` callback when the new scene enters.
- **Compile-time overrides and large-RPG best practices:** `P2E_UI_BINDINGS`,
  `P2E_UI_TEXT_BYTES`, `P2E_UI_BARS`, and `P2E_UI_FOCUS_SLOTS` in `p2e/runtime.h` are
  wrapped in `#ifndef` so custom builds can tune memory usage (`~86` bytes per binding
  plus `2` bytes per hash bucket in the scene arena; `P2E_VARS = 256` and
  `P2E_SCRIPT_STATE_BYTES = 64` remain fixed). For large RPG menus, reuse a small set
  of `detail.*` keys for the currently selected item instead of allocating per-entry
  detail bindings, pre-hash hot keys with `p2e_hash(...)` + `*_id` setters, and call
  `p2e_ui_clear_group` when closing temporary submenus.

See [`samples/skills_hud/`](../samples/skills_hud/README.md) for a 14-skill RPG Global HUD
example that uses only 14 persistent XP variables (`v0`–`v13`).

## Items, quests and dialogue

A project may have one `data/game.p2data` with its items, quests and conversations. Edit it in
**File > Game data...**, or by hand: it is JSON. Scripts name records by `p2e_hash("name")`.

| Record | Holds |
|---|---|
| Item | `title`, `description`, `max_count` 1..255, `slot`: `none`, `weapon`, `armor`, `accessory` |
| Quest | `title` and 1..8 `stages`, each the journal text for that stage |
| Dialogue | 1..64 `nodes`; the conversation starts at the first |
| Node | `speaker`, `text`, up to 2 `effects` on entry, up to 4 `choices`, and `next` (used without choices) |
| Choice | `text`, up to 2 `conditions` that must all hold, up to 2 `effects`, and `next` |

Every item, quest and dialogue also has an `id`, which saves refer to, and a `name` of at most 31
characters, unique among records of its kind. Keep the ID when you rename a record and never give
it to another. `next` is the number of a node in the same dialogue, counting from 0, or `null` to
end. A condition or effect has a `kind`, a `target` and a `value`:

| Kind | Target | Value |
|---|---|---|
| Condition `item_at_least` | item ID | count |
| Conditions `stage_equal`, `stage_at_least` | quest ID | stage |
| Conditions `var_equal`, `var_at_least` | variable 0..255 | number |
| Effects `give`, `take` | item ID | count |
| Effect `set_stage` | quest ID | stage |
| Effects `set_var`, `add_var` | variable 0..255 | number |

A quest stage is 0 (not started), 1 to its number of stages, or 255 (done).

From a script:

- Items: `p2e_item_count`, `p2e_item_give` and `p2e_item_take` (both return how many actually
  moved), `p2e_item_lookup`.
- A bag menu: `p2e_item_held(w, n, &name)` gives the nth held item, in the order of the `{n1}` to
  `{n8}` tokens below, so the row the player chose names its item. It returns 0 past the last one.
- Equipment: `p2e_equip` puts a held item in its slot, replacing what was there;
  `p2e_equipped(w, P2E_SLOT_WEAPON, &name)` asks. Taking the last copy unequips it.
- Quests: `p2e_quest_stage`, `p2e_set_quest_stage`.
- Conversations: `p2e_dialogue_start(w, self->entity, name)`, `p2e_dialogue_open`,
  `p2e_dialogue_choices` (how many are available now), `p2e_dialogue_choose(w, n)` (the nth
  available, from 0), `p2e_dialogue_advance` (a node without choices), `p2e_dialogue_close`.
  Ending or closing sends `P2E_EVENT_DIALOGUE_END` to the entity that started it.

A call with an unknown name changes nothing and returns 0, or `P2E_NONE` from
`p2e_item_lookup` and `p2e_quest_stage`. Items, equipment and stages last across scenes and are
saved; an open conversation ends with its scene and is not saved.

There is no built-in dialogue box. Ordinary **Text** components show the state through tokens:

| Token | Shows |
|---|---|
| `{ds}`, `{dt}` | The speaker and line of the open conversation |
| `{d1}` to `{d4}` | The available choices, in order |
| `{j1}` to `{j4}` | The journal text of the first to fourth quest under way |
| `{n1}` to `{n8}` | The title and count of the first to eighth item held |

A token with nothing to show is empty. To pick choices, give the choice texts a tag and use
[menu focus](#menu-focus). Long lines wrap only with a TrueType font and a wrap width; the
built-in bitmap font also has no accented letters. A font used by a text with one of these tokens
is cooked with every character in the game data.

While a record has an error, the game data window shows it beside the record. The file can be
saved unfinished, the editor's preview runs without the data, and building or exporting fails
until it is fixed.

## Limits

| What | Limit | When it is reached |
|---|---|---|
| Scripted entities | 256 a scene, one behaviour each | The cook fails |
| Script state | 64 bytes each | Fixed |
| Events waiting | 32 | Counted in `dropped_events`; the event is lost |
| Timers | 32 a scene | Counted in `dropped_events`; a due timer waits for room, it is not lost |
| Variables | 256 `int32_t` | Out-of-range calls do nothing |
| Runtime UI bindings, bars, focus memory | 64, 16, 8 per world | Setters return 0 when full |
| Items, quests, dialogues | 128, 32, 64 | The cook fails |
| Dialogue nodes | 64 each, 512 in all | The cook fails |
| Game data strings | 127 bytes each, 32 KiB in all | The cook fails |
| Keyframe animations, keys | 128 and 2048 a scene | The cook fails |
| Skin: joints, clips, sampled frames | 32, 16, 1200 (40 s at 30 a second) | The cook refuses the mesh |
| Skinned entities, their vertices together | 16 and 12288 a scene | The cook fails |
| Animation events | 8 a Skin component, names of 1 to 31 bytes | The cook fails |
| Entities attached to joints | 16 a scene | The cook fails |
| Save slots | 3 | Out-of-range requests do nothing |
| Sound requests in a frame, effect voices | 8, 16 | By priority: see [Sound](#sound) |
| Loops in a scene | 8 | A start returns 0 |
| Particle emitters, their maxima together | 16 and 512 a scene | The cook fails |
| Particles of one emitter | 256 | A full emitter gives no birth |
| Entities holding a path | 8 | `P2E_PATH_FULL` |
| Turns in a path, open search entries | 64 and 4096 | The path status says which |

There is no heap. Scripts run on the EE with everything else, so a long loop costs frame rate;
nothing interrupts it. Entity numbers are only meaningful inside the current scene.

## Saving

`p2e_request_save(w, slot)` stores the variables, held items, equipment, quest stages and the
current scene. `p2e_request_load(w, slot)` restores them and restarts that scene. The result comes
back as `P2E_EVENT_SAVED` or `P2E_EVENT_NOT_LOADED`.

Use the Inspector to opt each entity or prefab into a snapshot.

- **Saved** keeps local position, rotation (including yaw), current and maximum health, and the
  entity's enabled flag. It also keeps player velocity and the phase of a Mover, whose velocity
  follows its cooked path. A script can still move the entity during or after `start`.
- **Saved state** keeps the script's 64 state bytes. The engine calls `start` with fresh state and
  then restores the saved bytes before the first update. Start with **State layout version** 1
  and increment it when the behaviour changes how it uses those bytes. A changed behaviour
  or version reports `P2E_SAVE_STATE_VERSION` on load.
- To keep a spawned entity, mark its disabled, tagged pool slot **Saved**. The engine activates
  the same authored slot before calling any scripts, using its saved position and enabled state.
  Tick **Saved state** too if the slot's script needs its private state. Lantern Keeper's fireflies
  use both switches to preserve their position and flight phase. Timers start afresh.

The limits per scene are 64 authored snapshots, 32 script states and 32 saved pool slots.
The cooker and **PS2 Budget** show when a scene exceeds a limit. A save request that would exceed
one reports `P2E_SAVE_CAPACITY` without writing. Keep handles out of saved variables and script
state. A handle from before the load is invalid after the scene restarts. Find the new entity by
tag or use an authored reference.

Earlier saves stored only portable progress because the 2,048-byte cap was smaller than the
16 KiB that 256 scripts can use for state alone. Memory-card writes stall the game, entity handles
can change, and a project's next cook can use a different script layout. Projects can still use
variables to reconstruct objects in `start` where a snapshot would be unnecessary.

On PS2 the save goes to the memory card in slot 1; in Play mode to `.build/saves/` in the
project. Each slot is two files written alternately, so an interrupted write leaves the previous
save. Save only at deliberate points: a card write stalls the game (about 0.6 s for the first one
in PCSX2). On the card the folder is `P2E-` and the game ID in hexadecimal.

Keep the meaning of numbered variables across releases. The project ID in `project.p2proj`
identifies its save directory. If the saved scene was removed, loading starts at the startup
scene with the saved variables, items and quests. Snapshots in an existing scene use stable
authored IDs. Missing or incompatible targets in that scene cause the load to fail. Removed
items and quests are dropped, item counts are capped at the current maximum, and a quest
saved at a stage that no longer exists starts over.

Schema 1, 2 and 3 saves still load (zero-extending `v64`–`v255`). Schema 4 trims trailing zero
variables above 64 so projects using only `v0`–`v63` keep a 292-byte bare save (1 cluster), and
caps full saves at 10,368 bytes per copy (up to eleven 1 KiB card data clusters per copy). The
first-save card preflight uses the size of the actual copy plus five clusters for the new directory
and its icons.

## Keyframes

The **Keyframes** component moves an entity relative to where it was placed: offset, rotation and
scale at times in seconds, linear between keys, optionally looping and starting by itself.
`p2e_play` restarts it, `p2e_stop` holds it. It cannot be combined with a player, mover or spin.
This moves a whole entity; for a jointed character use a skin.

## Skeletal animation

A glTF or GLB mesh with one skin plays the animations that move its joints. Each is a clip with
the name it has in the file (31 bytes at most, no two alike). Choosing such a mesh adds a **Skin**
component: the clip it starts with, whether it starts playing and loops, and its speed (0 to 16).
The project needs the **Skeletal animation** feature, which needs 3D.

| Call | Does |
|---|---|
| `p2e_skin_play(w, entity, p2e_hash("walk"), 0.2f, 1)` | Plays a clip, blending from the current one over 0.2 s (at most 10), looping or not. Asking again for the clip that is playing does not restart it |
| `p2e_skin_clip(w, entity)` | The current clip's name hash |
| `p2e_skin_finished(w, entity)` | A clip that does not loop has reached its end; it holds its last pose |
| `p2e_skin_set_speed(w, entity, 1.5f)` | 0 holds the pose |

`p2e_skin_play` and `p2e_skin_set_speed` return 0, and change nothing, for an entity without a
skin, a clip it does not have or a speed out of range. The animation's state is not saved. So that
a console and the desktop agree, a clip's position moves in whole 1/60000ths of a second: at 60
steps a second the speed is kept to a thousandth.

### Animation events

A Skin component lists up to 8 events: a clip, a time in it and a name. When the playing clip
passes the time, the entity's own scripts get the event through `event`, in that step, with
`e->name` the name's hash, `e->target` the entity and `e->value` 0.

```c
static void footsteps(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    /* self->ref: the sound chosen in the Script component */
    if (e->name == p2e_hash("foot")) p2e_play_sound_at(w, self->ref, p2e_position(w, self->entity), 12.0f, 128);
}

P2E_REGISTER({.name = "footsteps", .event = footsteps});
```

- A looping clip sends each event once every time round. A time of 0 is sent when the clip starts.
  A step that passes an event more than once (a very high speed) sends it once.
- A clip being blended away from sends nothing. A held clip (speed 0), a finished one, a disabled
  entity and the editor's stopped view send nothing either.
- They wait in the same queue as other events. A full queue drops one and counts it in
  `dropped_events`. A scene without any script queues none.

### Holding things: joints

A child of an entity with a Skin can be attached to one joint of its mesh: choose it under
**Attach to joint** in the child's Inspector. The child then follows the joint through every clip
and blend, in view or not, and its Transform3D is relative to the joint: a sword at position 0 sits
in the hand. The joint's scale is not applied, so the child keeps its own size.

- Stopped views in the editor show the bind pose, with attached entities on it. Press **Play** to
  see them move.
- An attached entity, or one below it, cannot have a collider, and it cannot be a player. Test hits
  from a script instead, with the entity's position (`w->matrices[e].m[12..14]` is where it is
  drawn).
- The joint is found by name when the game is cooked. A name the mesh does not have, or has twice,
  fails the cook, and so does a parent without a Skin. Choosing another parent clears the joint.
- A scene has at most 16 attached entities. Each costs about as much as a character's palette does:
  see [BENCHMARKS.md](BENCHMARKS.md#events-attached-entities-and-root-motion-pcsx2-testsemulatoranimmjs).

### Root motion

Many walk and attack clips move the character forward in the animation itself. With **Root motion**
on in the Skin component, the root joint stays over the entity (its model X and Z stay at the
clip's first frame) and the movement is handed to scripts instead:

```c
static void walk(P2eWorld *w, P2eScript *self, float dt)
{
    float moved[3];
    float *position = p2e_position(w, self->entity);
    (void)dt;
    if (!p2e_skin_root_motion(w, self->entity, moved)) return;
    position[0] += moved[0]; /* world space, this step only */
    position[2] += moved[2];
}
```

The engine moves nothing by itself, so a character never walks through a wall unless a script
moves it there: check what is ahead (a ray, a navigation path) before applying it. The movement
carries on round a loop and is weighted over a blend. Turning and vertical movement stay in the
animation. It needs a skin with one root joint; the cook fails for one with several. The call
returns 0 and writes zeroes without the option. An entity's `position` is relative to its parent,
and the movement is in world space, so move an entity that has no parent.

What the engine does with the file:

- A vertex keeps its two largest joint weights. Cooking warns when the others it drops hold more
  than 0.05.
- Clips are sampled 30 times a second.
- A uniform scale on a joint in the bind pose is kept. Animated scale, a different scale on each
  axis, shear and morph targets are refused.
- The skinned mesh's own node transform is ignored, as glTF says.

Limits on the entity: no levels of detail (**Hide past** works), no baked light, and it adds
nothing to static collision. Give it a box collider if things should bump into it. There are no
animation state machines, per-bone levels of detail or ragdolls: choose clips from a script.

Vertices are skinned on the PS2's main processor, only for characters in view, every frame.
Measured cost is in [BENCHMARKS.md](BENCHMARKS.md#skeletal-animation-pcsx2-testsemulatorskinningmjs):
about 1 to 1.25 ms for each 1000 vertices plus 0.2 ms for each character, in the emulator. A character
of 1000 vertices or so is a sensible size; a scene at the 12288 vertex limit spends most of a
60 Hz frame on skinning alone. The cook warns above 6144
skinned vertices in a scene (about 6 ms in the emulator when they are all in view).

## World sectors

A 3D level that does not fit in memory at once can be split into **sectors**: parts whose meshes
and textures are loaded only near the camera. Put a **Sector** component on an entity and place
the content below it. The component has a box (half sizes along the world axes, centred on the
entity) and an **unload margin** in metres. A scene has at most 16 sectors, none inside another,
and the scene's **Resident sectors** setting (1 to 4, default 2) says how many are in memory at
once. The project needs the **World sectors** feature, which needs 3D; the scene needs a camera
and no 2D player, and the camera and the player stay outside every sector.

A sector is wanted while the camera is in its box, and stays wanted until the camera is outside
the box grown by the margin. If more are wanted than there are slots, the nearest centres win.
The sectors that hold the start view load with the scene, before its first frame.

While a sector is not loaded, its entities behave as disabled: they are not drawn, their scripts
and timers do not run, and their triggers and moving colliders are inactive. Their state,
positions and health stay and return with the sector. Static collision and navigation belong to
the scene and are always present, so a sector never takes the floor away. Events sent to unloaded
content are dropped.

The scripts of the sector entity itself keep running, so they can react and load ahead:

| Call | Does |
|---|---|
| `p2e_sector_state(w, entity)` | `P2E_SECTOR_UNLOADED`, `LOADING`, `LOADED` or `FAILED`; `NONE` if the entity has no Sector |
| `p2e_sector_pin(w, entity, 1)` | Wants the sector wherever the camera is, so it can load early; 0 releases the pin. Returns 0 if the entity has no Sector |

The entity's own scripts get `P2E_EVENT_SECTOR_LOADED` and `P2E_EVENT_SECTOR_RELEASED`
(`e->value` is the sector's index). Follow the events rather than counting steps: the desktop
loads in the following step, the console when the data has arrived. A pin still competes with the
other wanted sectors by distance, and pins are not saved.

```c
/* On a sector entity: its door opens once the room behind it is in memory. */
static void vault(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == P2E_EVENT_SECTOR_LOADED) p2e_play(w, self->ref);
}

P2E_REGISTER({.name = "vault", .event = vault});
```

While a sector is being read, a line your script prints with `printf` waits for the read, and
from a disc that can make a frame late. The runtime holds its own lines back until then.

A read that fails, or data that arrives damaged, is tried three times. Then the sector stays
`FAILED` and unloaded, the console prints a line, the game goes on, and the sector is tried again
after it has stopped being wanted.

With two players, each machine loads for its own camera, and the server too: rules that act in a
part of a level the server's camera is far from will find it disabled.

## Particles

A **Particle emitter** component throws small squares that face the camera: smoke, sparks, dust,
rain. It works on 3D entities, in metres, and on 2D entities, in canvas pixels (+y down). The
project needs the **Particles** feature.

| Setting | Meaning |
|---|---|
| Texture, Start and End color, Start and End size | What a particle looks like at birth and at death; it changes evenly between. No texture is plain white |
| Additive | Adds light, for fire and sparks; otherwise alpha blended, for smoke |
| Maximum | How many may live at once, 1 to 256. A full emitter gives no birth |
| Rate | Births a second, up to 200. 0 leaves only bursts |
| Burst at start | Born at once when the emitter starts, if it emits at start |
| Lifetime, Speed, each with +/- | Each particle takes a value in that range |
| Spread | The widest angle from the entity's up direction, 0 to 180 degrees |
| Gravity | Pulls down when positive, up when negative |

Once born, a particle keeps its own place: a moving emitter leaves a trail. There is no collision.
The entity's scale does not change particles. A disabled emitter, and one in a sector that is not
loaded, has none; enabling it starts it over. Particles are not saved and not sent to the other
player, and the same inputs give the same particles.

| Call | Does |
|---|---|
| `p2e_emit(w, entity, count)` | Asks for `count` particles at the end of this step; returns how many there is room for |
| `p2e_emission(w, entity, on)` | Turns births at the emitter's rate on or off; the living stay |
| `p2e_particle_count(w, entity)` | How many are alive or asked for |

```c
/* A burst of sparks where this entity is hit, from an emitter with rate 0. */
static void sparks(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == P2E_EVENT_DAMAGED) p2e_emit(w, self->entity, 24);
}

P2E_REGISTER({.name = "sparks", .event = sparks});
```

World particles are fogged and drawn with the blended meshes, farthest emitter first; particles
of one emitter are not sorted among themselves, which shows with large alpha-blended ones of
different colours. Canvas particles lie over the world and under the HUD. The editor's Scene view
shows world particles, not canvas ones. In PCSX2, 512 particles cost about 1.5 ms of EE time a
frame; what the GS takes to fill large ones on a console is not measured. Keep large
transparent particles few.

## Sky

A scene's **Sky** setting (select nothing, then look under the clear color) is a panorama around
the camera in 3D: the image's width goes once around and its height from straight up to straight
down (an equirectangular picture, for example 512x256). The middle of the image is ahead of a
camera that looks along -Z. The sky turns with the view and never moves with it, is not lit or
fogged, and hides nothing at any distance. **Tint** multiplies it. It needs a camera and the 3D
feature, and costs its texture in GS memory and about 75 KiB for its sphere. Use an **Auto** or
indexed [texture format](ASSET_PIPELINE.md#texture-formats) for a large one.

## Marks on surfaces

A decal is a flat square laid on a surface: a bullet hole, a scorch mark, a painted arrow. Use
the built-in **Quad** mesh (1 by 1, facing +Z) with an alpha-blended or additive material, or a
cutout one. Placed by hand, turn it to face out of the wall and lift it a little off it.

From a script, `p2e_place_on_surface(w, entity, point, normal, lift)` puts an entity at `point`,
its front along `normal`, lifted by `lift` metres; its scale stays. With `p2e_hitscan` and a pool
of disabled quads, that marks where shots land:

```c
/* On the player: square fires, and the oldest of eight marks is used again. */
static void gun(P2eWorld *w, P2eScript *self, float dt)
{
    float origin[3], direction[3];
    uint32_t mark, tag = p2e_hash("mark");
    P2eShot shot;
    (void)dt;
    if (!(p2e_pressed(w) & P2E_PAD_SQUARE) || !p2e_aim(w, origin, direction)) return;
    if (p2e_hitscan(w, origin, direction, 60.0f, p2e_player(w), &shot) != P2E_QUERY_HIT || shot.target != P2E_NONE)
        return;
    mark = p2e_spawn(w, tag);
    if (mark == P2E_NONE) { /* all in use: free them one by one, oldest first */
        uint32_t n = 0, i = P2E_NONE, at = (uint32_t)self->state.i[0];
        while ((i = p2e_find(w, tag, i)) != P2E_NONE) {
            if (n++ == at % 8u) mark = i;
        }
        self->state.i[0]++;
    }
    if (mark != P2E_NONE) p2e_place_on_surface(w, mark, shot.point, shot.normal, 0.02f);
}

P2E_REGISTER({.name = "gun", .update = gun});
```

The GS depth buffer holds 16 bits, so a mark too close to its wall flickers or vanishes at a
distance. One depth step at distance d is about d squared / (65535 x near): with the camera's
near distance at 0.1 m that is 2 cm at 11 m and 6 cm at 20 m. Lift by at least that, or raise the
near distance. There is no projection onto the geometry and no clipping: a mark near a corner
hangs over it.

## Vehicles and races

Arcade cars, a track with laps and a camera that follows. The project needs the **Vehicles**
feature, which needs 3D. Without it none of this is linked.

### A car

A **Vehicle** component goes on a 3D entity. The entity's mesh and children are the body,
facing -Z. A scene has at most 8.

| Setting | Meaning | Default |
|---|---|---|
| Driver | Pad, Computer or Script; one vehicle at most is driven by the pad | Pad |
| Top speed, Reverse speed | m/s; top speed 1 to 100 | 30, 8 |
| Acceleration, Braking, Coasting drag | m/s every second | 12, 30, 4 |
| Steering, Left at top speed | Degrees a second, and the share of it left at top speed. Nothing turns at rest | 120, 0.5 |
| Grip, Handbrake grip | How fast sideways speed dies, a second | 8, 1.5 |
| Collision radius | The one sphere that collides, 0.1 to 10 m | 0.9 |
| Ride height | How far the entity is carried above the ground | 0.5 |
| Skill | Scales the computer driver's speed, 0.1 to 1 | 0.8 |

The pad drives with cross (accelerate), square (brake, then reverse), the left stick or D-pad
(steer) and circle (handbrake). In the editor's Play, W or Up also accelerates, S or Down also
brakes and Space is the handbrake.

A car is one sphere that drives on the ground, tilts with it, falls under gravity off a ledge
and slides along walls, losing its speed into them. A surface within about 53 degrees of level is
ground; steeper is wall. Ramps and curbs up to about 0.4 of the radius are driven up. There are
no jumps (a car leaving a ramp falls from where it left), no rolling down a slope at rest, no
suspension and no tyre model. Cars push each other apart and exchange speed along the line
between them. No speed the settings allow takes a car through a wall.

Give the car and its children no colliders: the radius is its collision. What holds a car in the
hierarchy may move it aside but not turn, scale or move it, and a car cannot also be a player,
mover, spin, keyframe animation, camera or socket. A car that falls 50 m below where it was
authored is put back: on the track if the scene has one, else where it started.

A car that is disabled, or a child of a [sector](#world-sectors) that is not loaded, stands as it
is, with its race state, and goes on when it is back. That includes a computer driver, so keep
racing cars out of sectors.

### A track

A **Track point** component marks a point along the lap: its **Number** (0 is the start and
finish line), a **Half width**, and whether it is a **Checkpoint**. Point 0 is always one. Put the
points on the ground. A track has 3 to 128 points numbered without gaps or repeats, and 2 to 32
checkpoints; until it does, the editor shows the scene and a build is refused. The number of
**Laps** (1 to 99, default 3) is a scene setting. The Scene view draws the gates, the line along
the points and the direction of each gate.

A checkpoint is a gate across the track, as wide as twice the half width and 4 m up and down.
The movement of a step is tested against it, so speed cannot skip it, and only crossing it
forwards counts. A lap counts when every checkpoint was crossed in order and then the line; a
missed one means no lap. Cars start behind the line, so their first crossing counts nothing.

### The computer driver

It steers for a place a little way along the points, slows for the turns it can see coming and,
if it went past a checkpoint without crossing it, turns back for it. Standing still with the
throttle on for a second, it reverses; after 6 s without getting a metre further it is put back
on the track, at the last track point it reached. It does not steer around obstacles or other cars, so keep the
line between points clear of them. It drives by where the points are: give a tight turn several
points. The same inputs give the same race on the same build.

### A chase camera

A **Chase camera** component on an entity with a Camera: the entity it **Follows**, its
**Distance** behind, **Height** and **Stiffness** (how fast it catches up, a second). It looks
over what it follows, and comes closer rather than pass through a wall. The camera entity has no
parent. The Game view shows it where it will start.

### Scripts

| Call | Does |
|---|---|
| `p2e_vehicle(w, entity)` | The car's state: position, velocity, heading, controls, `lap`, `checkpoint` (the next one), `place`, `lap_steps`, `last_lap_steps`, `best_lap_steps`, `finish_steps`, `wrong_way`. NULL if not a car |
| `p2e_vehicle_drive(w, entity, throttle, brake, steer, handbrake)` | The controls of a script-driven car, held until changed; steer -1 is left |
| `p2e_vehicle_control(w, entity, on)` | Takes control from the driver or gives it back; without it the car coasts to a stop |
| `p2e_vehicle_speed(w, entity)` | Forward speed in m/s, negative when reversing |
| `p2e_race_laps(w)`, `p2e_race_checkpoints(w)` | Of the scene's track, 0 without one |

Times are in steps of 1/60 s. A car's race clock starts at the first step it has control, so a
countdown is a timer that gives control back. The car's own entity receives
`P2E_EVENT_CHECKPOINT` (value: the checkpoint, 0 for the line), `P2E_EVENT_LAP` (laps done) and
`P2E_EVENT_FINISH` (place).

```c
/* A 3 s countdown: put this on any entity of the race scene. */
static void control(P2eWorld *w, int on)
{
    uint32_t e;
    for (e = 0; e < p2e_entity_count(w); e++) p2e_vehicle_control(w, e, on);
}
static void hold(P2eWorld *w, P2eScript *self)
{
    control(w, 0);
    p2e_timer(w, self->entity, p2e_hash("go"), 3.0f, 0);
}
static void go(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    (void)self;
    if (e->name == p2e_hash("go")) control(w, 1);
}

P2E_REGISTER({.name = "countdown", .start = hold, .event = go});
```

The race is not saved. In PCSX2 eight computer cars cost about 0.4 ms of EE time a frame
(emulator figure; [benchmarks](BENCHMARKS.md#arcade-vehicles-pcsx2-testsemulatorvehiclesmjs)).

## Prefabs

Right-click an entity and choose **Save as prefab**; **Add > Prefab** places instances. An instance
is ordinary entities in the scene, so prefabs cost nothing at run time. **Apply to the prefab and
its instances** and **Reload instances from the prefab** update them; an instance keeps its name,
placement, enabled state and script settings. Only instances in the open scene are updated, and
writing the prefab file is not undone by Undo.

## Testing on the desktop

Play mode compiles `scripts/` with the editor's compiler (TinyCC on Windows and Linux, Apple's
on macOS; `MERCURY_CC` names another) and reloads them when a source changes; errors appear in
the console. Press Stop and Play again to use new code.
The desktop and PS2 compilers differ, so build for PS2 before relying on a change: `int` and
`float` sizes match, but warnings and undefined behaviour need not.

## Two actors and views

A first-person scene can be driven by two to four players (the arena's
[networked match](MULTIPLAYER.md#first-person-arena)). The script calls without a slot still mean
the first. `p2e_actor_count` says how many there are, 1 to 4, and `p2e_actor_entity`,
`p2e_actor_input`, `p2e_actor_pressed`, `p2e_actor_aim` and `p2e_actor_place` take the slot.

For a person's instant-hit weapon call `p2e_actor_hitscan(w, slot, ...)` instead of
`p2e_hitscan`: on a network server it judges the shot against what that person saw
([lag compensation](NETWORK_PROTOCOL.md#lag-compensation)); everywhere else it is the same call.

A project whose script is to run over a network is split in two. A behaviour registered with
`.view = 1` is a **view**: it runs in single player and on a client, and may only read the world and
change what is shown or heard (2D entities, sounds, the camera through `p2e_set_camera`). The other
behaviours are **rules** and run only where the game is simulated: in single player and on the
server. A client therefore sees of the rules only what a snapshot carries: actors, variables 0Ã¢â‚¬â€œ47,
and the enabled flag, position and rotation of entities. Keep what a view needs in those variables,
and count things such as shots so a view can notice a rise. `p2e_view_slot` says whose eyes a view
draws for. `p2e_scale` returns an entity's local scale, which is not replicated; the arena's view
uses it to keep a player's own body out of their camera. Put view entities after rules entities in
the scene so they show what the same step did.

The [PlayStation 2 client](MULTIPLAYER.md#playstation-2-client) is the same split: a build with the
Network feature runs only the views, on what the server sends.

## Foundry Circuit

The `arena` template copies [arena.c](../samples/arena/scripts/arena.c) into the new project.
The match controller owns the clock, scores and respawn timers. Three drones acquire targets
by sight, remember the last position they saw, and follow cooked paths. Each of the eight Pulse
slots advances along a swept segment each step. If the pool is full, the player keeps the round
and can retry on the next step. Drones retry after their normal firing interval. A charge
pickup reappears after five seconds.

`p2e_place_fps_player(w, eye, yaw)` moves the first-person camera and controller together
for a respawn. The yaw is in radians, with zero looking down negative Z. The call levels the
view and clears vertical motion. Like other script changes to a position, the new transform
is available to collision queries after the next transform update.

## Sunspur Circuit

The `racing` template copies [racing.c](../samples/racing/scripts/racing.c) into the new project.
One scene holds the menu, the race and the results, and the `director` moves between them; racing
again reloads the scene. Each car's `car` behaviour sets its engine sound from
`p2e_vehicle_speed`, leaves dust and skid marks when the car slides, and stalls a car that lost
more than 2 m/s in one step without braking or touching another car.

The rivals drive with the engine's computer driver, which corners at 0.8 of what the car can
turn. So that skill 1 can still be beaten by good driving and beats poor driving, their cars
steer 145 degrees a second against the player's 125, with skills 1.0, 0.95 and 0.9. The host test
`core.racing` drives the same pad three ways: braking late with the stick wins the race, and
holding the accelerator and steering late finishes behind.

A changed circuit is built by `p2cook racetrack`; see
[Starting from the Racing template](TUTORIALS.md#starting-from-the-racing-template).

## The Quiet Bell

The `rpg` template copies [rpg.c](../samples/rpg/scripts/rpg.c) and its
[game data](../samples/rpg/data/game.p2data) into the new project. One `field` controller in each
map moves between walking, talking, the bag and a turn-based fight, and shows the entities that
belong to that state by tag. Both combat rules use the same items, numbers and `hit` events.
Everything a save needs is in the variables, the held items, the equipment and the quest stage, so
`start` behaviours rebuild opened chests and defeated foes from variable bits. A script freezes
the player during a menu or conversation by putting it back where it was.

See [Starting from the RPG template](TUTORIALS.md#starting-from-the-rpg-template).

### Two players over a network

The same script runs [co-op on a server](MULTIPLAYER.md#co-op-role-playing-game); in single player
nothing changes. What it does for a party is what a script of your own would do:

- `var 31` (`P2E_PARTY_VAR`) is 0 in single player; on a server it is 4 plus a bit for each player
  seated. `var 30` (`P2E_PARTY_LEAD_VAR`) is the player who holds the menu, the talk or the turn.
  The second player's health is in `var 29`.
- A server snapshot carries variables 0 to 31, the items, quest stages and equipment, the open
  dialogue, the menu focus, which entities are enabled and where up to 48 of them have moved. Keep
  what a view needs in those.
- `p2e_actor_menu_update` moves a menu by one player's presses, and `p2e_actor_inside` tells whether
  the second player stands in a trigger, which the runtime fires only for the first.
- The second body is an entity of each level with the ID `52b0000000000002`, disabled for single
  player and with no script of its own; the template also tags it `partner`.
- A behaviour with `.view = 1` runs only for the person at the screen: the template's shows `YOU:
  P1` or `P2`.
