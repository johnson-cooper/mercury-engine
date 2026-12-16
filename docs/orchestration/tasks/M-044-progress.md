# M-044 World sectors: report

Branch `johnson-cooper/mercury-sectors`, base `9a6d496`. Finished 2026-12-16. Everything below was
run on the finished code unless it says otherwise. PCSX2 figures are emulator figures; hardware
validation is pending.

## Commits
`git log 9a6d496..HEAD`: 185f1d2 (runtime, portable), 3aff9af (cooker, budget, editor), the
fixtures and `core.sectors` commits, d52eb8c, 5fc7237 (console), ad2bba7 (PCSX2 check), 2938677,
0e7735d (docs), cf937eb (diagnostic build), c9ed8be, 24e5ccf, 0dc594a, and the commit that adds
this report with the sector undo test.

## Done
- Runtime: PAK 12 sector records, loader checks, sector group windows, the policy
  (`runtime/common/src/sector.c`), unloaded behaviour, script calls and events.
- Console: `runtime/ps2/ee/sectors.c` (reader thread, slots, telemetry), loader, renderer GS
  slots, a second RPC client for the music lock, a device gate for card saves.
- Cooker, `sectors` feature, budgets; editor component, setting, boxes, budget window.
- PAK 12 fixtures (`golden/GAME12.PAK`, `dialogue/GAME12.PAK`, `inspect_pak12.py`).
- `core.sectors`; `tests/emulator/sectors.mjs` in `suite.ps1`; `features.mjs` covers `sectors` off.
- Docs: GAMEPLAY, ASSET_PIPELINE, TUTORIALS, TESTING, MEMORY_BUDGETS, BENCHMARKS.

## Commands and results
| Command | Result |
|---|---|
| `cmake --build build --config Release` | No errors, no warnings |
| `ctest --test-dir build -C Release` | 35/35 |
| `cmake -S . -B build-asan -DP2E_ASAN=ON`, Debug build, `ctest --test-dir build-asan -C Debug` | 35/35, no AddressSanitizer report (the build prints LNK4300 about incremental linking) |
| `tests/emulator/suite.ps1 -OutDir runtime/ps2/build/suite-m044` | 48/48 steps PASS, on 0dc594a; only tests and documents changed since |

Suite steps, all PASS: build-vu, build-ee, build-off, build-lean, vu_layout, scene-starter,
scene-vu, scene-ee, scene-profile-off, scene-alpha, scene-near, scene-rotate, scene-missing,
scene-corrupt, scene-platformer, scene-roundtrip, scene-restart, scene-dense, scene-transforms,
compare, compare-menu, indexed, atlas, sectors, walkthrough, boot, memory, profile, diag, dma,
saves, gameplay, combat, enemy, arena, dialogue, rpg, streaming, mixer, disc, mmce, saves-mmce,
crash, recovery, soak-short, skinning, animation, features. The `dialogue`, `enemy`, `combat`,
`arena` and `rpg` steps build their script fixtures with the PS2 toolchain, so the changed public
structs are covered.

## Figures
- `game.elf` of the runtime template: before 2,290,128 bytes; after 2,389,708 (`sectors` on);
  2,300,780 with `P2E_FEATURE_SECTORS=0` (.text +824, .data, .rodata and .bss unchanged, no
  sector symbol). File sizes include debug information; sections in MEMORY_BUDGETS.md.
- Sector loads (suite `sectors` step, `host:`): 51.3 to 68.0 ms over 3 to 4 frames for 848 to
  883 KB, no late frame; start view 23.6 ms. Release 17 to 19 us.
- Damaged sector: 3 tries, `FAILED`, the game went on and loaded the next sector.

## Where C20 was silent or needed a choice
- Nearest centres win among all wanted sectors, pinned ones included, so a pin can lose.
- A disabled sector entity is not wanted. Timers of unloaded content pause; events sent to
  unloaded content are dropped; movers and spins go on, as for disabled entities.
- Whether the slots fit is checked by the cooker and by the console when the scene loads, not by
  `p2e_pak_open`: a PAK too large for the console still opens on a computer.
- Sectors need a camera and no 2D player; camera and players cannot be inside one.
- A scene change or restart reads the sectors again, also for the same scene.
- The main thread is lowered to priority 64 (reader 63) the first time a scene with sectors
  starts. While a read is in flight the runtime holds back its own periodic lines, because
  stdout and file reads share the SDK's lock; the heartbeat then comes a few frames late.
- A script's own `printf` during a read would still wait for that read.
- `late` in the load line counts any frame over 25 ms while that sector loaded, whatever
  caused it.

## Limits and not done
- Two players: each world loads for its own camera, so a server disables parts of the level far
  from its own view. Documented in GAMEPLAY.md; a design decision for later.
- Read errors on the device were not injected for sectors; the retry path was exercised only by
  damaged data. A read that fails uses the same `loader_read` retries as scene groups.
- Music on a memory card or disc while sectors load was not tried; the check boots from `host:`.
- No hardware run.

## How to check
`cmake --build build --config Release`, `ctest --test-dir build -C Release`,
`node tests/emulator/sectors.mjs build/Release/p2cook.exe build/editor/Release/mercury-engine.exe`.
ASan: the MSVC `bin/Hostx64/x64` folder must be on `PATH`, or the test programs hang at start.
The suite's logs are in `runtime/ps2/build/suite-m044/logs` (ignored by git, UTF-16).

## Uncommitted
Nothing.
