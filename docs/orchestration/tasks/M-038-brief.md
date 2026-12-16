# M-038: audio mixing and voice priority

## Goal
Scripts set a sound's volume, pan and priority, the music and effects volumes, and play a sound at
a position. Desktop Play and the PS2 build make the same voice decisions from shared code.

Contract: **C16** in [INTERFACE_CONTRACTS.md](../../INTERFACE_CONTRACTS.md). Follow it. If it is
wrong or cannot be met, say so to the coordinator with the reason before changing it.

## Start from
`mercury/integration` at the commit that added this brief. Read `AGENTS.md`,
`docs/EMULATOR_INSTANCES.md`, `runtime/ps2/ee/audio.c`, `runtime/ps2/iop/audio.c` and `stream.c`,
`editor/app/play.cpp` and `p2e_play_sound` in `runtime/common/src/gameplay.c`.

## You own
- `runtime/common/**` for the mixer and calls, `runtime/ps2/ee/audio.*`, `main.c`, `runtime/ps2/iop/**`
- `editor/app/play.*`
- `samples/**` only for the listening project, `CMakeLists.txt`, `tests/**`
- `docs/GAMEPLAY.md`, `docs/TESTING.md`, `docs/MEMORY_BUDGETS.md`, `docs/BENCHMARKS.md`
- `docs/orchestration/tasks/M-038-progress.md`

Do not edit the other records in `docs/orchestration/`, README, CHANGELOG or the website.

## Acceptance
1. Everything C16 lists, with each rule of the allocator and the queue tested in CTest.
2. A PCSX2 check in `tests/emulator/`, added to `suite.ps1`, giving what C16's "Proof" asks for.
3. A small listening project with a written list of what a person should hear, for desktop Play
   and PCSX2. You cannot hear it: say so, and do not claim the sound is verified.
4. MSVC Release without warnings; ASan clean.
5. The default game ELF's size before and after, and the `audio`-off build still links.
6. The suite fails any step that prints `warning:`. Build the script fixtures of the `dialogue`,
   `enemy`, `combat`, `arena` and `rpg` checks with the PS2 toolchain if you change a public struct.
7. Run the existing checks that touch what you changed: `walkthrough`, `gameplay`, `streaming`,
   `features`, `arena`, `rpg`.

## Notes
- No PAK format or save change.
- Disk is limited (about 8 GB free on E:). Keep build output in your worktree and no more than one
  build tree of each kind.
- The emulator is this worktree's private instance only. Emulator figures are not hardware figures.

## Report
Commit on your branch as you go; keep `M-038-progress.md` current (done, next, uncommitted, how to
check). It ends as your report: commits, commands run, actual results, what is not done.
