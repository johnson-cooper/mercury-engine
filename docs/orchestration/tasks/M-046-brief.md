# M-046 Arcade vehicles and tracks

Read `AGENTS.md`, contract C22 in `docs/INTERFACE_CONTRACTS.md`, the collision queries (C4,
`runtime/common/include/p2e/query.h`, `collision.c`), the character controller (`fps.c`), the
actor and input boundary (C3/C5) and the feature handling in `tools/asset_cooker/`. C22 is the
specification; where it is silent or cannot work, say so in your report and do the smallest thing
that holds its intent. Commit vehicle movement, track and race rules, chase camera and computer
driver separately.

## You own
- `runtime/common/**`, `runtime/ps2/**`
- `editor/**`, `tools/asset_cooker/**`
- `CMakeLists.txt`, `tests/**`
- `docs/GAMEPLAY.md`, `docs/ASSET_PIPELINE.md`, `docs/TUTORIALS.md`, `docs/TESTING.md`,
  `docs/MEMORY_BUDGETS.md`, `docs/BENCHMARKS.md`
- `docs/orchestration/tasks/M-046-progress.md`

Do not edit the other records in `docs/orchestration/`, the contracts, README, CHANGELOG or the
website. Do not change the project templates: several checks compare their pictures. A playable
racing template is the next task (M-047), not this one.

## Acceptance
1. C22, each rule tested in CTest, including loader checks of every new count, offset and index,
   and no tunnelling through a thin wall at the highest speed the cooker accepts.
2. Editor: the Vehicle, Track point and Chase camera components, the laps scene setting, the
   gates drawn in the Scene view, undo and saving, driving in Play with keyboard and pad. Old
   projects open unchanged.
3. PAK 14 with fixtures as earlier versions added theirs; `vehicles` off links and reserves
   nothing.
4. PCSX2: the check C22's "Proof" asks for, added to `tests/emulator/suite.ps1`. Look at its
   screenshots yourself; a passing number is not enough.
5. MSVC Release without warnings; CTest and ASan clean.
6. The default game ELF's size before and after, and the measured cost of 8 vehicles (emulator
   figures).
7. The suite fails any step that prints `warning:`. If you change a public struct, build the
   script fixtures of the `dialogue`, `enemy`, `combat`, `arena` and `rpg` checks with the PS2
   toolchain.
8. A format change touches every check: run `tests/emulator/suite.ps1` once on your finished
   code (about 30 minutes, a new `-OutDir`) and report each step.

## Notes
- Sectors (C20) read the disc while frames go on. A line printed from the frame loop during a
  read waits for it: any new periodic line must be held as the others are (`sectors_reading()`).
  A SIF server takes one request at a time: never call one server from two EE threads (D-029).
- A vehicle in an unloaded or disabled sector does not move. Say what a computer driver does
  there.
- One build tree of each kind, inside your worktree; remove your own suite output folders you no
  longer need, and nothing outside your worktree. `E:` has about 12 GB free. Do not search
  `runtime/ps2/build` recursively.
- Use only this worktree's private emulator instance. Emulator figures are not hardware figures.
  Run long checks in the foreground or with a bounded wait.

## Report
Commit on your branch as you go; keep `M-046-progress.md` current (done, next, uncommitted, how to
check). It ends as your report: commits, commands run, actual results, what is not done.
