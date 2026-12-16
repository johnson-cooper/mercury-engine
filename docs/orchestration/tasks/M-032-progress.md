# M-032 report: combat core (C11)

Base `6deaeab`. C11 is implemented as written. No PAK change, no new source file, nothing
uncommitted.

## Where it is

- API: `p2e/game.h` (now includes `p2e/query.h`). `P2eWorld` gains `health`.
- Health, damage, refill on activate: `runtime/common/src/gameplay.c`.
- `p2e_hitscan`: `runtime/common/src/collision.c`. `p2e_aim`: `runtime/common/src/fps.c`.
- Host tests: end of `tests/unit/core/test_collision.cpp` (`core.collision`), placed there so
  that `CMakeLists.txt` did not need a new file.
- Scripted scene, injected input and expected result: `tests/unit/core/combat/`, shared with
  `tests/emulator/combat.mjs` and `combat.c`. `suite.ps1` has the `combat` step.
- `docs/GAMEPLAY.md`, section Combat (its example compiles with `ee-gcc -Wall -Wextra`).

## Choices where C11 is silent

- `p2e_damage(w, e, 0)` on a living target sends `p2e.damaged` with value 0. `p2e.died` has
  value 0. `p2e_heal` returns nothing.
- `p2e_activate` refills the whole subtree it resets.
- Hitscan requires an entity to be both enabled and placed. A despawned one is gone at once
  (`p2e_query_ray` still sees its box until the next transform update); a spawned one is hit
  from the next update. Despawn and activate in the same step leave it at the old place until
  that update.

## Results (Windows, 2026-12-16)

- MSVC Release, editor included: no warnings. CTest 28/28.
- MSVC AddressSanitizer (`-DP2E_ASAN=ON`, editor off): CTest 25/25. Its only build warnings are
  C5072 and LNK4302, about missing debug information.
- PS2Build (GCC): default game and the combat test ELF build and link without warnings.
- PCSX2: `combat.mjs` passes; the PS2 line equals the host line. `walkthrough.mjs` and
  `gameplay.mjs` pass.
- Editor Play mode (TinyCC) compiles and loads the scene's three behaviours.

## EE cost

- Per entity: 4 bytes of scene arena, the array rounded up to 16. `P2eWorld` +4 bytes.
- Default game, no combat calls: text 309,356 -> 309,284 (-72, GCC inlines `collision.c`
  differently with a second caller), data 268,316 and bss 10,394,660 unchanged.
- Code linked when used: `p2e_hitscan` 1,524, `shot_box` 556, `p2e_damage` 448, `p2e_aim` 256,
  `p2e_heal` 76, `p2e_set_health` 64, `p2e_health` 44, `p2e_health_max` 44: 3,012 bytes.
- `p2e_hitscan`, 32 living targets, 2,700 static triangles, 256 rays each, **PCSX2 EE cycle
  counter, not hardware** (no cache model: first and repeated calls cost the same):

| Rays | Average | Worst | Static ray alone, average |
|---|---|---|---|
| Round the player, reach 64 (62 targets, 186 walls, 8 misses; 269 triangle tests) | 48,918 (166 us) | 125,111 (424 us) | 71,288 |
| Across the level over everything (all misses; 625 triangle tests) | 80,955 (275 us) | 111,209 (377 us) | 70,084 |

The first row is cheaper than the static ray alone because boxes are tested first and a target
hit shortens the walk through the grid.

## Left for the coordinator

- `docs/INTERFACE_CONTRACTS.md`: C11 still says "planned". `docs/TESTING.md` has no `combat.mjs`
  row. Neither file is mine.
- Not run: full `suite.ps1`, console, macOS, Linux, GCC sanitizers.

## Check

```text
cmake --build build --config Release
ctest --test-dir build -C Release
node tests/emulator/combat.mjs build/Release/p2cook.exe
```
