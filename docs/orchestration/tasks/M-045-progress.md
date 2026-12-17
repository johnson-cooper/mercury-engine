# M-045 Particles, sky and decals: report

Base `840f90c`, branch `johnson-cooper/mercury-effects`. Contract C21. Model
claude-sonnet-5-5, effort high. 2026-12-16. All emulator figures are PCSX2's; hardware
validation is pending.

## Commits

| Commit | Holds |
|---|---|
| `52f0a07` | Particles: runtime (`runtime/common/src/particles.c`), VU1 path for the world and GS sprites for the canvas, PAK 13, cooker, budget report, editor component and views, host tests, fixtures |
| `e0dae73` | Sky: cooker-made sphere, common draw, PS2 and GL state, scene setting, editor setting |
| `37008e2` | Decals: built-in Quad, `p2e_place_on_surface` |
| `e5420f8` | `tests/emulator/effects.mjs`, in `suite.ps1`; `particles` off in `features.mjs` |
| `8757acc` | GAMEPLAY, ASSET_PIPELINE, TUTORIALS, TESTING, MEMORY_BUDGETS, BENCHMARKS |

The commits after these only change this file.

## Results

- MSVC Release, clean rebuild: no warnings. CTest 38/38.
- ASan Debug: CTest 38/38. The build prints 21 linker notes `LNK4300` (ASan turns off
  incremental linking) and no compiler warnings.
- `tests/emulator/suite.ps1` on the finished code, output
  `runtime/ps2/build/suite-m045`: **all 49 steps pass**, exit code 0:
  build-vu, build-ee, build-off, build-lean, vu_layout, the 14 scene-* boots (starter, vu, ee,
  profile-off, alpha, near, rotate, missing, corrupt, platformer, roundtrip, restart, dense,
  transforms), compare, compare-menu, indexed, atlas, sectors, effects, walkthrough, boot,
  memory, profile, diag, dma, saves, gameplay, combat, enemy, arena, dialogue, rpg,
  streaming, mixer, disc, mmce, saves-mmce, crash, recovery, soak-short, skinning, animation,
  features.
  The suite fails a step that prints `warning:`, and it holds the script fixtures of
  `dialogue`, `enemy`, `combat`, `arena` and `rpg` built with the PS2 toolchain (`P2eWorld`
  and `P2eRenderer` each gained a member).
- `effects`: a sky, alpha, additive and canvas emitters at 512 particles, and a mark placed
  by a script. Desktop against console: mean 1.70, 1.83% of pixels over 24, 5.66 around the
  mark. The same comparison gives 9.94 without the particles, 41.23 without the sky and 63.61
  around the mark without it. I looked at the pictures: all are where the editor has them.
  Heap, arena and texture figures do not move, and no frame is late.

| Load | EE time for the particles | Frame's EE work |
|---|---|---|
| 400 world + 112 canvas | 1,501 us | 1,740 us |
| 512 world, large, over the sides | 1,659 us | 1,908 us |
| 512 canvas | 885 us | 1,085 us |

PCSX2 does not model the GS's fill time, so overdraw from large transparent particles is not
measured.

### Default template ELF (PS2Build, gcc)

| Build | `game.elf` | .text | .data | .rodata | .bss |
|---|---|---|---|---|---|
| Before (`840f90c`) | 2,391,220 | 327,080 | 269,092 | 21,672 | 10,810,468 |
| `particles` on | 2,463,608 | 336,664 | 269,092 | 21,896 | 10,811,620 |
| `particles` off | 2,402,928 | 328,568 | 269,092 | 21,736 | 10,810,468 |

Off, no particle symbol is linked and nothing is reserved.

## Where C21 is silent or cannot work

- **The 2 ms warning cannot fire.** No load within the 512 limit cost 2 ms, so the cooker
  reports emitters and particles and has no warning below the limit (the limit itself fails
  the cook). `BENCHMARKS.md` says so.
- "Burst at start" is born when the emitter starts, only if it emits at start.
- "Spread angle" is the largest angle from the entity's up direction, 0 to 180 degrees.
- Positive gravity pulls down (-y in the world, +y on the canvas). The entity's scale does not
  change particles.
- Canvas particles lie over the world and under the HUD (after the last item that is not in
  screen space). The editor's Scene view does not draw them; the Game view and Play do.
- "The same inputs give the same particles": random numbers, ages, birth counts and colours
  are integer. Positions and velocities are single-precision floats, which may differ in the
  last bits between the EE and a computer.
- The placement call is `p2e_place_on_surface(w, entity, point, normal, lift)`. The top keeps
  to +Y, and points to -Z on a floor or ceiling. A parent with unequal or negative scale
  skews the result. An entity attached to a joint is not allowed for.
- Script calls: `p2e_emit`, `p2e_emission`, `p2e_particle_count`.

## Not done, and for the coordinator

- No run on a console.
- `features` builds and boots `particles` without 3D and without 2D, in scenes without
  emitters; particles have only been seen drawn in builds with both.
- Seen while writing the check, older than this task: across a very large triangle with fog,
  the GS spreads the fog evenly over the screen and the editor over the distance, so the two
  pictures differ. The check's floor has fog off for that reason.
- README, CHANGELOG, the website, the contract and the shared records are untouched; they need
  the feature, PAK 13 and the new script calls.
- Kept in the worktree (not in git): `build/`, `.emu/`,
  `runtime/ps2/build/suite-m045` (logs) and `runtime/ps2/build/effects-c6LCuM` (the effects
  pictures). The other suite output folders are removed.

## How to check

```sh
cmake -S . -B build && cmake --build build --config Release && ctest --test-dir build -C Release
python -I tests/fixtures/inspect_pak13.py
node tools/emulator/pcsx2-instance.mjs setup
node tests/emulator/effects.mjs build/Release/p2cook.exe build/editor/Release/mercury-engine.exe
```
