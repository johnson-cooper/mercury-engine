# M-052 A late frame by phase in the sectors check

Read `AGENTS.md`, contract C20 in `docs/INTERFACE_CONTRACTS.md`, D-029 in
`docs/orchestration/DECISIONS.md`, `tests/emulator/sectors.mjs`, `runtime/ps2/ee/profile.c`
(`print_due`, `sectors_reading`), the heartbeat in `runtime/ps2/ee/main.c`, `audio.c` (the music
stream), records R-067 and R-073 in `docs/orchestration/TEST_RESULTS.md`, and
`tasks/M-050-progress.md`.

## The fault

The disc run of `sectors.mjs` can show one late frame while a sector loads. It depends on when the
music starts relative to the loads: M-050 reproduced it on `40d9f5c` by delaying the music start
by 100 ms. **Suspected, not proven:** a printed report line waits behind a music-stream read the
IOP is doing; the EE knows of its own sector reads but not of the stream's.

## Acceptance

1. The cause is measured: show what the late frame was waiting for, with times taken on the EE
   (and on the IOP if needed), on a run that reproduces it. If the suspicion is wrong, say so.
2. It is fixed, and `sectors.mjs` passes with the music start delayed by 0, 50, 100 and 200 ms,
   three runs each, without relaxing what it checks: no late frame, no underrun, no read error.
3. The delay used for this is a test setting, not something a game build carries.
4. A game outside a profiling build is considered: state whether it can see the same late frame
   (anything that prints or calls the IOP while the stream reads), with evidence.
5. MSVC Release without warnings; CTest clean. PS2 builds without warnings. Run
   `tests/emulator/suite.ps1` once on your finished code (a new `-OutDir`; about an hour) if you
   change anything under `runtime/`.

## You own

`runtime/ps2/**`, `tests/emulator/**`, `docs/TESTING.md`,
`docs/orchestration/tasks/M-052-progress.md`. Do not edit the other records in
`docs/orchestration/`, the contracts, README, CHANGELOG or the website; write proposed text in
your report.

## Notes

- A SIF server takes one request at a time: never call one from two EE threads (D-029). A printed
  line waits for a file read in flight.
- Reading-while-running behaviour must be checked from a disc image.
- PS2Build is the only PS2 build system. Use only this worktree's private PCSX2 instance
  (`node tools/emulator/pcsx2-instance.mjs setup|launch|stop|status`), never the shared one, and
  stop it when done. Leave its Ethernet adapter off except where `network.mjs` turns it on.
- Do not run timing checks while a build of yours is running.
- **Disk:** `E:` had 16 GB free on 2026-12-17. Keep one build tree; remove your own output folders
  you no longer need, and nothing outside your worktree. Do not search `runtime/ps2/build`
  recursively.
- Emulator results are not hardware results. Say what stays unproven.

## Report

Commit on your branch as you go; keep `M-052-progress.md` current (done, next, uncommitted, how to
check, and the output folder of a long run before you start it). It ends as your report: commits,
commands run, actual results, what is not done. If you run short of usage, say exactly where each
part stands.
