# M-041 Looping effects, sound handles and music transitions

Read `AGENTS.md`, contracts C16 and C17 in `docs/INTERFACE_CONTRACTS.md`,
`docs/orchestration/tasks/M-038-progress.md`, `runtime/common/src/mixer.c` and both platforms'
audio code. C17 is the specification; where it is silent or cannot work, say so in your report
and do the smallest thing that holds its intent.

## You own
- `runtime/common/**`, `runtime/ps2/ee/audio.*`, `runtime/ps2/ee/main.c`, `runtime/ps2/iop/**`
- `editor/**`, `tools/asset_cooker/**`
- `samples/listening/**`, `CMakeLists.txt`, `tests/**`
- `docs/GAMEPLAY.md`, `docs/AUDIO.md`, `docs/TUTORIALS.md`, `docs/ASSET_PIPELINE.md`,
  `docs/TESTING.md`, `docs/MEMORY_BUDGETS.md`, `docs/BENCHMARKS.md`
- `docs/orchestration/tasks/M-041-progress.md`

Do not edit the other records in `docs/orchestration/`, the contracts, README, CHANGELOG or the
website.

## Acceptance
1. Everything C17 lists, with each voice, handle and fade rule tested in CTest.
2. The `Loops` setting on a sound asset: in the Inspector, saved in the project, honoured by the
   editor and `p2cook`, with the size limit failing the cook.
3. The `mixer` PCSX2 check (or a new one in `suite.ps1`) giving what C17's "Proof" asks for.
4. `samples/listening` extended with loops, a moving source, pitch and a music fade, with what a
   person should hear. You cannot hear it: say so, and do not claim the sound is verified.
5. MSVC Release without warnings; CTest and ASan clean.
6. The default game ELF's size before and after, and the `audio`-off build still links.
7. The suite fails any step that prints `warning:`. If you change a public struct, build the
   script fixtures of the `dialogue`, `enemy`, `combat`, `arena` and `rpg` checks with the PS2
   toolchain.
8. Run the existing checks that touch what you changed: `walkthrough`, `gameplay`, `streaming`,
   `features`, `arena`, `rpg`, `mixer`.

## Notes
- No PAK format or save change.
- Disk is limited (about 7 GB free on E:). Keep build output in your worktree, no more than one
  build tree of each kind, and do not search `runtime/ps2/build` recursively.
- Use only this worktree's private emulator instance. Emulator figures are not hardware figures.

## Report
Commit on your branch as you go; keep `M-041-progress.md` current (done, next, uncommitted, how to
check). It ends as your report: commits, commands run, actual results, what is not done.
