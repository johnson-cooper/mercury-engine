# AI and enemies

There is no behaviour-tree or state-machine editor. Enemies are C behaviours built from health, navigation paths and sight tests.

## Building blocks

| Need | Call |
|---|---|
| Health | `p2e_set_health(w, e, max)`, `p2e_health`, `p2e_heal`, `p2e_damage` (sends `P2E_EVENT_DAMAGED`, then `P2E_EVENT_DIED` once at 0) |
| Find the player | `p2e_player(w)`, `p2e_world_position` |
| Route | `p2e_path_request`, `p2e_path_status`, `p2e_path_follow`, `p2e_path_cancel` |
| Sight | `p2e_query_segment` from eye to target |
| Memory | `self->state` (64 bytes), game variables |
| Time | `p2e_timer` for think delays |

## A chaser

```c
static void follower_update(P2eWorld *w, P2eScript *self, float dt)
{
    self->state.f[0] -= dt;
    if (self->state.f[0] <= 0.0f && p2e_path_status(w, self->entity) != P2E_PATH_PENDING) {
        p2e_path_request(w, self->entity, p2e_position(w, self->entity), p2e_position(w, p2e_player(w)));
        self->state.f[0] = 0.5f;
    }
    p2e_path_follow(w, self->entity, self->param[0], dt);
}
```

This is the gameplay guide's follower. It asks twice a second. `param[0]` is speed.

## Rules for paths

- A path belongs to one entity. A request returns `P2E_PATH_PENDING`, `BUSY`, `FULL` (8 holders) or `UNAVAILABLE`.
- The answer arrives in a later step: `READY`, `NONE`, `OPEN_LIMIT` (more than 4096 open entries) or `LENGTH_LIMIT` (more than 64 turns).
- Searches run one at a time, 128 expansions a step. Do not request every step.
- `p2e_path_follow` moves position only; the entity must have no parent and nothing else keeps it out of walls.
- Moving doors are not in the grid.

## The sample enemies

Foundry Circuit's three drones acquire targets and cross the arena (see [Play and edit Foundry Circuit](arena.html)); The Quiet Bell's crabs and
moths close in and strike (see [The Quiet Bell](rpg.html)). The repository's `tests/unit/core/enemy` holds a patrol, chase and give-up enemy.

## Not available

No perception system, no steering around other agents, no behaviour authoring tool.

## Verification

Written from the gameplay guide's navigation section and samples. The follower code is the guide's own and was compile-checked with the other
[scripting examples](scripting-examples.html) only in similar form.

## Next

[Collision and navigation authoring](collision-navigation.html).
