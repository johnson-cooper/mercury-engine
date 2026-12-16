# M-040 Animation events, attachment sockets and root motion

Read `AGENTS.md`, contracts C15 and C18 in `docs/INTERFACE_CONTRACTS.md`,
`docs/orchestration/tasks/M-037-progress.md`, `runtime/common/src/skin.c` and the skin import and
cooking code. C18 is the specification; where it is silent or cannot work, say so in your report
and do the smallest thing that holds its intent.

## You own
- `runtime/common/**`, `runtime/ps2/**` where the contract needs it
- `editor/**`, `tools/asset_cooker/**`
- `CMakeLists.txt`, `tests/**`
- `docs/GAMEPLAY.md`, `docs/ASSET_PIPELINE.md`, `docs/TUTORIALS.md`, `docs/TESTING.md`,
  `docs/MEMORY_BUDGETS.md`, `docs/BENCHMARKS.md`
- `docs/orchestration/tasks/M-040-progress.md`

Do not edit the other records in `docs/orchestration/`, the contracts, README, CHANGELOG or the
website.

## Acceptance
1. Events, sockets and root motion as C18 says, each rule tested in CTest.
2. Editor: the events list and the root motion option on the Skin component, the joint choice on a
   child of a skinned entity, with undo, saved in the scene file. Old projects open unchanged.
3. PAK 11 with the loader checking every new count and index, and the fixtures other versions
   added for theirs.
4. PCSX2: the check C18's "Proof" asks for, in `skinning.mjs` or a new check in `suite.ps1`.
5. MSVC Release without warnings; CTest and ASan clean.
6. The default game ELF's size before and after, and the `skinning`-off build still links and
   reserves nothing.
7. The suite fails any step that prints `warning:`. If you change a public struct, build the
   script fixtures of the `dialogue`, `enemy`, `combat`, `arena` and `rpg` checks with the PS2
   toolchain.
8. A format change touches every check: run `tests/emulator/suite.ps1` once on your finished
   code (about 30 minutes, a new `-OutDir`) and report each step.

## Notes
- Disk is very limited (under 6 GB free on E:). One build tree of each kind, inside your
  worktree; remove your own suite output folders you no longer need, and nothing outside your
  worktree. Do not search `runtime/ps2/build` recursively.
- Use only this worktree's private emulator instance. Emulator figures are not hardware figures.
  Run long checks in the foreground or with a bounded wait.

## Report
Commit on your branch as you go; keep `M-040-progress.md` current (done, next, uncommitted, how to
check). It ends as your report: commits, commands run, actual results, what is not done.
