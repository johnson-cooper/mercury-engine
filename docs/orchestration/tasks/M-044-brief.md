# M-044 World sectors

Read `AGENTS.md`, contract C20 and the "Scene groups and streamed sound" part of
`docs/INTERFACE_CONTRACTS.md`, `runtime/ps2/ee/loader.c`, `main.c`, `renderer.c`, the group code
in `runtime/common/src/pak.c` and `world.c`, the music stream in `runtime/ps2/iop/`, and the group
and budget code in `tools/asset_cooker/`. C20 is the specification; where it is silent or cannot
work, say so in your report and do the smallest thing that holds its intent. If the loading
mechanism you need is risky (threads, non-blocking file calls), prove it on the private PCSX2
instance with a small check before building on it.

## You own
- `runtime/common/**`, `runtime/ps2/**`
- `editor/**`, `tools/asset_cooker/**`
- `CMakeLists.txt`, `tests/**`
- `docs/GAMEPLAY.md`, `docs/ASSET_PIPELINE.md`, `docs/TUTORIALS.md`, `docs/TESTING.md`,
  `docs/MEMORY_BUDGETS.md`, `docs/BENCHMARKS.md`
- `docs/orchestration/tasks/M-044-progress.md`

Do not edit the other records in `docs/orchestration/`, the contracts, README, CHANGELOG or the
website.

## Acceptance
1. C20, each rule tested in CTest, including loader checks of every new count, offset and index.
2. Editor: the Sector component and the resident-sectors setting with undo and saved, the boxes
   drawn in the Scene view, sector sizes in the budget window. Old projects open unchanged.
3. PAK 12 with fixtures as earlier versions added theirs; `sectors` off links and reserves
   nothing.
4. PCSX2: the check C20's "Proof" asks for, added to `tests/emulator/suite.ps1`.
5. MSVC Release without warnings; CTest and ASan clean.
6. The default game ELF's size before and after, and the measured load times (emulator figures).
7. The suite fails any step that prints `warning:`. If you change a public struct, build the
   script fixtures of the `dialogue`, `enemy`, `combat`, `arena` and `rpg` checks with the PS2
   toolchain.
8. A format change touches every check: run `tests/emulator/suite.ps1` once on your finished
   code (about 30 minutes, a new `-OutDir`) and report each step.

## Notes
- One build tree of each kind, inside your worktree; remove your own suite output folders you no
  longer need, and nothing outside your worktree. Do not search `runtime/ps2/build` recursively.
- Use only this worktree's private emulator instance. Emulator figures are not hardware figures.
  Run long checks in the foreground or with a bounded wait.

## Report
Commit on your branch as you go; keep `M-044-progress.md` current (done, next, uncommitted, how to
check). It ends as your report: commits, commands run, actual results, what is not done.
