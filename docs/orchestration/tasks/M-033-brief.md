# M-033 navigation and a simple enemy

Read AGENTS.md, contracts C12, C11 and C4 in `docs/INTERFACE_CONTRACTS.md`, `p2e/game.h`,
`runtime/common/src/fps.c`, how M-014 added a scene feature and a format version, and
`tests/emulator/combat.mjs`. Start from the integration commit named at dispatch.

Implement C12, then a simple enemy script that patrols between points, chases the player when it
sees them (`p2e_hitscan` or a segment query for sight) and loses them again.

## Acceptance

- Cooker and loader tests: flat floor, wall, gap, stairs within and beyond step height, steep
  slope, low ceiling, too large a level, stacked floors, a scene without the setting, and damaged
  sections rejected (extend the PAK mutation tests).
- Search tests: shortest path on known grids, no path, each limit, cancel, queue order, the same
  result from two runs, and the work done per step bounded.
- Older source projects cook unchanged apart from the version. Golden fixtures for the new
  version are added; earlier ones stay.
- The enemy scene is built by a test, not a template. Host and private PCSX2 runs give the same
  outcome (the enemy reaches the player around a wall). Add it to `tests/emulator/suite.ps1`.
- Report measured PS2 cost per step at your expansion count, the worst search on a full 128 by
  128 grid, PAK bytes per grid, arena bytes and EE size added.
- `docs/GAMEPLAY.md` describes the calls. MSVC Release without warnings, full CTest, ASan,
  PS2Build link without warnings.

## Ownership

`runtime/common/**`, `tools/asset_cooker/**`, the scene checkbox in `editor/app/`, format version
references in tests and docs that would otherwise be wrong, `tests/unit/core/**`,
`tests/fixtures/**` (new files), your emulator test and one line in `suite.ps1`,
`docs/GAMEPLAY.md`, and `tasks/M-033-progress.md`. Stop and ask if C12 cannot be met as written.

## Running things

Use only this worktree's private PCSX2 instance. Run only the emulator checks your change can
affect; the coordinator runs the full suite after the merge because the format changes. Commit
progress in steps as AGENTS.md says.
