# M-034 FPS arena slice

Read AGENTS.md, section 12 of `MERCURY_ENGINE_MASTER_PROMPT.md`, contracts C4, C10, C11 and C12 in
`docs/INTERFACE_CONTRACTS.md`, `p2e/game.h`, `docs/GAMEPLAY.md`, `runtime/common/src/fps.c`,
`tools/asset_cooker/firstperson.cpp` and `gameplay.cpp` (how a template ships its scripts),
`tests/unit/core/enemy/` and `tests/emulator/enemy.mjs`. Start from the integration commit named at
dispatch.

Make a small, original arena shooter as a new project template, `arena`, playable against bots.

## The game

- One enclosed arena with cover and at least one height change, generated art and sounds only
  (no downloaded or commercial assets).
- Two weapons: one hitscan (`p2e_hitscan`) and one that fires visible, pooled projectiles that
  travel and can miss. Each has its own fire rate and damage; limited ammunition with pickups for
  at least one. R1 fires, L1 or TRIANGLE switches. Keep the existing move, look, jump and use
  controls.
- At least three bots that patrol, find the player and each other by sight, path round walls
  (`p2e_path_*`), aim with a delay and some error, and fire.
- Health for the player and bots, death, respawn after a delay at one of several spawn points,
  kills counted per side, a score limit, a result screen and a restart.
- HUD: health, weapon, ammunition, score, crosshair. A shot, a hit, damage taken and a death each
  give something to see or hear.
- A short title or pause menu only if the existing menu calls make it cheap.

## Shape

- Scripts live in `samples/arena/scripts/` and are copied into the project by the template, as
  `lantern.c` is. `p2cook new <folder> <name> arena` and the editor's new-project dialog create it.
- Match rules run from fixed steps and `P2eInput` only, with no dependence on what is drawn.
  M-039 will move them to the dedicated server, which runs no scripts today; do not build that.
- Use the existing calls. If one is missing (for example placing the player at a spawn point with
  a given look direction), add the smallest additive call to `p2e/game.h` and name it in your
  report. Do not change PAK or save formats; stop and ask if you cannot do without.
- Every pool and table is bounded, with a defined result when it is full.

## Acceptance

- A host test plays a scripted match from injected input: the player kills with each weapon, is
  killed and respawns, a bot reaches the player around cover, and the score limit ends the match.
- The private PCSX2 run of the same input prints the same result line. Add it to
  `tests/emulator/suite.ps1`.
- On PCSX2, record the frame cost during the match (update and total work, average and worst, late
  frames) with all bots active and projectiles in flight. The target is 60 frames a second with no
  late frames; report it if you miss it and what costs the time.
- Screenshots from the desktop preview and from PCSX2 that you have looked at, committed to
  nothing but your report's description; keep the files under `build/`.
- MSVC Release without warnings, full CTest, PS2Build link of the arena without warnings.
- `docs/TUTORIALS.md` gains a short section on starting from the template.

## Ownership

`samples/arena/**`, `tools/asset_cooker/**`, the template entry in `editor/app/`, the script
embedding in `CMakeLists.txt`, additive changes in `runtime/common/**`, `tests/unit/**` for the
arena and the compiler test, your emulator test and one line in `suite.ps1`, `docs/GAMEPLAY.md`,
`docs/TUTORIALS.md`, and `tasks/M-034-progress.md`.

## Running things

Use only this worktree's private PCSX2 instance. Run only the emulator checks your change can
affect. Commit progress in steps as AGENTS.md says.
