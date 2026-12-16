# M-045 Particles, sky and decals: progress

Base `840f90c`, branch `johnson-cooper/mercury-effects`. Contract C21.

## Done

- **Part 1, particles**: runtime (`runtime/common/src/particles.c`, both draw paths), PAK 13
  (emitter and sky sections), cooker, budget report, editor component and views, host tests
  (`core.particles`, `core.roundtrip`, `document`), PAK 13 fixtures. CTest 36/36 (MSVC
  Release). The default template's PS2 build had no warnings. Not yet run in PCSX2.

## Next

1. Part 2, sky.
2. Part 3, decals (built-in Quad, placement call).
3. PCSX2 check in `tests/emulator/suite.ps1`, the particle warning threshold, docs, ASan,
   ELF sizes, script fixtures, the full suite.

## Uncommitted

Nothing but what is being worked on.

## How to check

```sh
cmake -S . -B build && cmake --build build --config Release && ctest --test-dir build -C Release
python -I tests/fixtures/inspect_pak13.py
```

## Where C21 is silent: choices made

- "Burst at start" is born when the emitter starts, only if it emits at start.
- "Spread angle" is the largest angle from the entity's up direction, 0 to 180 degrees.
- Positive gravity pulls down (-y in the world, +y on the canvas).
- The entity's scale does not change particles.
- Canvas particles are drawn under the HUD, over the rest of the canvas. The editor's Scene
  view does not draw them.
- Random numbers, ages, birth counts and colours are integer. Positions and velocities are
  single-precision floats, which may differ in the last bits between the EE and a computer.
