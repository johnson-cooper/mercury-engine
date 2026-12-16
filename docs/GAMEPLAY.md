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

Show a variable in any Text component with `{v0}` to `{v63}`.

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
  spawn. `p2e_var`/`p2e_set_var` are 64 integers that survive scene changes and are saved.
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
- **Presentation**: sounds, keyframe animations, sprite sheet clips.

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
with `p2e_focused(w)`. The highlight RGBA replaces the item's authored text
color for bitmap and cooked fonts. The world holds one focus, which clears on
a scene change or restart and lives outside the save data. Navigation uses
button edges, so holding a direction produces one move.

## Limits

| What | Limit | When it is reached |
|---|---|---|
| Scripted entities | 256 a scene, one behaviour each | The cook fails |
| Script state | 64 bytes each | Fixed |
| Events waiting | 32 | Counted in `dropped_events`; the event is lost |
| Timers | 32 a scene | Counted in `dropped_events`; a due timer waits for room, it is not lost |
| Variables | 64 `int32_t` | Out-of-range calls do nothing |
| Keyframe animations, keys | 128 and 2048 a scene | The cook fails |
| Save slots | 3 | Out-of-range requests do nothing |
| Entities holding a path | 8 | `P2E_PATH_FULL` |
| Turns in a path, open search entries | 64 and 4096 | The path status says which |

There is no heap. Scripts run on the EE with everything else, so a long loop costs frame rate;
nothing interrupts it. Entity numbers are only meaningful inside the current scene.

## Saving

`p2e_request_save(w, slot)` stores the variables and the current scene;
`p2e_request_load(w, slot)` restores the variables and restarts that scene. Positions, script
state and spawned entities are not saved: derive them from variables in `start`, as the lanterns
in the sample do. The result comes back as `P2E_EVENT_SAVED` or `P2E_EVENT_NOT_LOADED`.

On PS2 the save goes to the memory card in slot 1; in Play mode to `.build/saves/` in the
project. Each slot is two files written alternately, so an interrupted write leaves the previous
save. Save only at deliberate points: a card write stalls the game (about 0.6 s for the first one
in PCSX2). On the card the folder is `P2E-` and the game ID in hexadecimal.

Changing the order of variables or removing a scene breaks existing saves. Renaming the project
does not; `"id"` in `project.p2proj` names the save data.

## Keyframes

The **Keyframes** component moves an entity relative to where it was placed: offset, rotation and
scale at times in seconds, linear between keys, optionally looping and starting by itself.
`p2e_play` restarts it, `p2e_stop` holds it. It cannot be combined with a player, mover or spin.
This is not skeletal animation.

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
