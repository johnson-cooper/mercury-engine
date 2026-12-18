# Native C scripting reference

Mercury behaviours are compiled C99. Use this reference after [Your first script](first-script.html).
Install the editor's script compiler through [tool setup](getting-started.html#2-set-up-ps2build)
where your operating system requires it.

## 1. Register and attach behaviours

Place C files under `scripts/`, include `p2e/game.h` and use `P2E_REGISTER` in exactly one
source file to list all the project's behaviours. Match each entity's **Behaviour** field to
the table entry's `name`. During Play, compiler diagnostics appear in **Console**.

| Callback | Signature | When it runs |
|---|---|---|
| start | `void (P2eWorld *w, P2eScript *self)` | First enable or activation of this entity in the scene. |
| contact | `void (P2eWorld *w, P2eScript *self, int entered)` | A player enters or leaves the entity's trigger. |
| update | `void (P2eWorld *w, P2eScript *self, float dt)` | Each simulation step while enabled. |
| event | `void (P2eWorld *w, P2eScript *self, const P2eEvent *e)` | A queued event is delivered. |
| destroy | `void (P2eWorld *w, P2eScript *self)` | The entity is disabled by despawning. |

`self->entity` is a dense scene index. `self->param` holds four author values. `self->ref`
refers to an entity, scene or sound selected in the editor. Its interpretation belongs to the
behaviour. The 64 bytes under `self->state` reset on spawn.

## 2. Choose the right interface

- Use `p2e_pressed` for one-shot actions and `p2e_input` for held buttons and analog input.
- Use `p2e_find` and tag hashes for authored entities, and use pools with `p2e_spawn` for
  temporary objects. Check for `P2E_NONE` before using a returned entity index.
- Store durable progress in game variables and the item and quest APIs. A save request is
  queued and the result comes back through status and events.
- Keep network rules in the game's authority. Client view behaviours can use the view seat and
  game data provided in snapshots. See [the co-op template](gameplay.html#two-players-over-a-network).
- Match calls to the enabled project features. Data and behaviour code that refer to an optional
  module need that module in the target build.

## 3. Find examples

[Scripting examples by area](scripting-examples.html) has a short example for each group of calls, compile-checked as one file.

The generated sections below list every function with its signature and the header's own note.

### More examples

The [gameplay guide](gameplay.html) shows calls in context for input and timers, combat,
navigation, menus, saves, animation, sound, particles and vehicles. The generated sample
projects contain the complete C sources exercised by the template play tests.

## Common mistakes

Avoid C globals for per-entity state. Avoid allocating gameplay objects dynamically.
A view behaviour on a client receives neither the rule timers nor the rules' queued events.

## Next

For a first playable example use [Lantern Keeper](top-down.html). For a list of every exported
behaviour declaration, see the header-generated sections below. The header also includes
platform binding and state helpers used by engine integrations.
