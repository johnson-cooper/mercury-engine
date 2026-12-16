# M-033 report: navigation and a simple enemy

Base `8b1d97f`, branch `johnson-cooper/mercury-nav`.

## What is in it

- PAK 8: scene section `P2E_SEC_NAV` (16-byte header, then per cell an `int16` floor height in cm
  and a neighbour mask), loader checks, cooker flood (`NavProbe`, `navGrid` in `cook.cpp`), the
  `navigation` scene setting and its editor checkbox.
- Incremental A* and the `p2e_path_*` calls (`gameplay.c`, `p2e/game.h`): 128 expansions a step,
  open list 4096, 8 path holders, 64 waypoints.
- `GAME8.PAK`, `tests/fixtures/inspect_pak8.py`; earlier golden fixtures kept.
- Tests in `tests/unit/core/test_collision.cpp` (cooking, loader mutations, search, queue,
  follow, the scripted enemy), the enemy scene in `tests/unit/core/enemy/`, the PS2 driver
  `tests/emulator/enemy.{mjs,c}` and its line in `suite.ps1`.
- `docs/GAMEPLAY.md` navigation section; PAK version in `README.md` and `CHANGELOG.md`. No
  changelog entry for navigation itself (not in my ownership).

## Choices where C12 says nothing

- A path is named by its owning entity; there are no handles. A finished path keeps one of the 8
  places until cancel, despawn, disable or activate.
- `BUSY` (the entity's earlier request is pending), `FULL` and `UNAVAILABLE` are returned by the
  request. Open list and waypoint overflow are statuses of the search.
- Following: in the step of a new request the entity goes on along its earlier path; if the search
  takes longer it holds still, because the new path starts where it was asked from. Without this a
  long search could send it through a wall.
- Grid problems (too large, start not on a floor) block export, like other scene problems.
- The search is in `gameplay.c` and its tests in `test_collision.cpp`, so that no `CMakeLists.txt`
  changed. A separate `nav.c` needs one line there.
- `P2eWorld.nav_open_limit` lets a test reach the open-list limit.
- "Expansions" counts entries taken from the open list, replaced ones included.

## Measured (private PCSX2, EE cycle counter; not hardware)

| Case | Result |
|---|---|
| Scripted yard, 38 searches | each 1 step; average 14,485, worst 24,553 cycles |
| 128×128, diagonal across open floor | 1 step, 194,255 cycles (the worst step seen, 0.66 ms) |
| 128×128, unreachable goal | 222 steps, 15.5 M cycles, worst step 144,264 |
| Same with pillars | 192 steps, 13.2 M cycles, worst step 132,610 |
| 128×128, 10 % blocked | ready, 37 waypoints, 36 steps, worst step 111,269 |
| 128×128, serpentine | `LENGTH_LIMIT` after 186 steps, worst step 117,783 |

- PAK: 16 + 3 bytes a cell, 49,168 bytes for 128×128 (49,152 more on disc after sectors).
- Arena: 5 bytes a cell + 32 KiB open list + about 1.5 KiB: about 114 KiB at 128×128, 41 KiB at
  40×40.
- EE size, default game: text +3,696 bytes, data and bss
  unchanged. Scripts that call `p2e_path_*` link about 2.2 KB more.
- Cooking the flat 128×128 scene took 172 ms in all.

## Checks

On the final code:

- MSVC Release with the editor, `cmake --build build --config Release`: no warnings.
  `ctest --test-dir build -C Release`: 28/28.
- ASan (`cmake -S . -B build/asan -DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF`): 25/25. The only build
  warnings are C5072 and LNK4302 (no debug info in that configuration). Put the MSVC
  `bin/Hostx64/x64` folder on `PATH` first, or the tests stop at a missing
  `clang_rt.asan_dynamic-x86_64.dll` dialog.
- `python tests/fixtures/inspect_pak8.py`: pass.
- PS2Build (`--toolchain gcc`) of the default game and of the enemy stage: no warnings.
- Private PCSX2: `node tests/emulator/enemy.mjs build/Release/p2cook.exe` passes, with the same
  result line as the host test.
- `combat.mjs`, `gameplay.mjs` and `walkthrough.mjs` pass. They ran before the last change to
  `p2e_path_follow`, which none of them calls.
- The `GAMEPLAY.md` example compiles with `ee-gcc -Wall -Wextra`.

ASan found one bug, in the new test code: `navDamaged` took the grid offset from a freed buffer,
so its grid-only damage loop had not damaged the grid. Fixed; it now passes with a bounds check.

## Not done

- No console run. The editor checkbox was seen in a screenshot, not clicked.
- Cooking time was measured on a flat floor only.
- `docs/INTERFACE_CONTRACTS.md` still says C12 is planned; `DEVELOPMENT_STATUS.md` and
  `docs/TESTING.md` are the coordinator's.
