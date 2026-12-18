# Input mapping and pads

Scripts see a pad. The desktop maps a keyboard and gamepads to it; the PS2 reads the pad directly.

## What a script sees

`P2eInput` holds `buttons` (bit set) and the sticks `left_x`, `left_y`, `right_x`, `right_y`, each -1 to 1 with +y down.

| Button | Bit |
|---|---|
| `P2E_PAD_SELECT`, `P2E_PAD_START` | 0x0001, 0x0008 |
| `P2E_PAD_UP`, `RIGHT`, `DOWN`, `LEFT` | 0x0010, 0x0020, 0x0040, 0x0080 |
| `P2E_PAD_L1`, `P2E_PAD_R1` | 0x0400, 0x0800 |
| `P2E_PAD_TRIANGLE`, `CIRCLE`, `CROSS`, `SQUARE` | 0x1000, 0x2000, 0x4000, 0x8000 |

`p2e_input(w)` is held state of the primary actor; `p2e_pressed(w)` returns buttons that went down this step.
For a second player use `p2e_actor_input(w, slot)` and `p2e_actor_pressed`. Slots 0 and 1; beyond them is neutral input.

## Desktop keys in Play

| Template kind | Keys |
|---|---|
| 2D | arrows or WASD, Space |
| First person | WASD walk, arrows look, Space jump, E use |
| Arena | W A S D, arrows, Space jump, F fire, V switch weapon, Enter restart |
| Racing | W or Up accelerate, S or Down brake, Space handbrake, steer with the stick/D-pad/left and right |
| RPG | arrows or WASD, Space talk, V bag, X back |
| Menus | arrows, Enter |

A gamepad works in Play: the left stick moves, the right stick looks, Cross jumps and confirms.

## Mapping

**There is no key rebinding or input-mapping editor.** The mapping above is fixed. To change what a button does, change the
script that reads it. To add two-player local input, use the actor API (`p2e_actor_*`) with a network or local actor set.

## Example

```c
if (p2e_pressed(w) & P2E_PAD_CROSS) jump(w, self);
move_x = p2e_input(w)->left_x;
```

See [scripting examples](scripting-examples.html#input).

## Verification

Keys are from the template instructions in the existing walkthroughs and Getting Started; button bits from `runtime.h`. Not rerun
in Play for this page.

## Next

[Cameras](cameras.html), [scripting reference](scripting-reference.html).
