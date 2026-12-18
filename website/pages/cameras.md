# Cameras

A 3D scene is drawn through its first visible **Camera**. A 2D scene uses the canvas camera, which follows the player.

## Authoring

1. Add a **Camera** component to an entity. Move and rotate it with the Scene view tools. Choose **Game** above the Viewport to
   see its view.
2. The camera must not be inside a sector. The player and camera stay outside every sector.
3. First-person templates put the camera at the player's eye; `p2e_aim` returns the eye and look direction.
4. A **Chase camera** component (on an entity with a Camera) follows an entity from behind: **Follows**, **Distance**, **Height**,
   **Stiffness** (how fast it catches up, a second). It comes closer rather than pass through a wall. The camera entity has no parent.
   A scene has at most 8 chase cameras.

## From a script

| Call | Use |
|---|---|
| `p2e_set_camera(w, entity)` | Choose the camera a view uses; an invalid or disabled camera falls back to the first enabled one |
| `p2e_actor_place`, `p2e_place_fps_player` | Put a first-person eye and yaw |
| `p2e_look_rotation(q, yaw, pitch)` | Quaternion for a look direction |

## Listener

Positional sound uses the camera as listener in a 3D scene.

## Limits

Network clients each choose their own camera (`p2e_view_slot`). A view behaviour on a client receives neither rule timers nor
queued events.

## Verification

From the gameplay guide, `game.h` and the racing walkthrough. Not rerun interactively.

## Next

[Vehicles tuning](vehicles-tuning.html), [Explore Relay Station](first-person.html).
