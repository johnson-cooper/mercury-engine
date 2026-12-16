# M-032 combat core: health, damage and hitscan

Read AGENTS.md, contracts C11 and C4 in `docs/INTERFACE_CONTRACTS.md`, `p2e/game.h`,
`p2e/query.h` and `tests/emulator/gameplay.mjs` (how a test drives a scripted scene). Start from
the integration commit named at dispatch.

Implement C11 as written, in the shared runtime.

## Acceptance

- Host tests: every rule in C11, including spawn refill, event order and a full event queue,
  ties, `ignore`, a wall between shooter and target, a moving box on a target, disabled and dead
  targets, invalid input, and identical results from identical runs.
- A small scripted first-person scene, built by a test (not a template), in which injected input
  aims and shoots targets, picks up ammunition and kills one. `tests/emulator/combat.mjs` runs it
  in the private PCSX2 instance and checks the same outcome a host test gets from the same
  inputs. Add it to `tests/emulator/suite.ps1`.
- Report the measured PS2 cost of `p2e_hitscan` with 32 targets and a populated static grid, the
  EE size added and the bytes per entity.
- `docs/GAMEPLAY.md` describes the calls with a short example.
- MSVC Release without warnings, full CTest, ASan, PS2Build link without warnings.

## Ownership

`runtime/common/**`, `tests/unit/core/**`, `tests/emulator/combat.mjs` with its C driver, one line
in `tests/emulator/suite.ps1`, `docs/GAMEPLAY.md`, and `tasks/M-032-progress.md`. Stop and ask if
C11 cannot be met as written or needs a PAK change.

## Running things

Use only this worktree's private PCSX2 instance (`node tools/emulator/pcsx2-instance.mjs
setup|launch|stop|status`). Run only the emulator checks your change can affect, not the full
suite. Commit progress in steps as AGENTS.md says.
