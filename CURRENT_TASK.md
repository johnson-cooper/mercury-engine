# Current task

No worker task is open. **Milestone 6 (hardware budget tools) is merged and passes in PCSX2**;
T-008 is closed.

Needs the user:
1. A physical PS2 test: `node tools/hardware/package.mjs`, then its `CHECKLIST.md`. It includes
   the benchmarks; their `P2EPERF.TXT` files are the first console numbers, and the first VU1 and
   GS evidence. The profile targets should be revised from them.
2. Play in PCSX2 with a pad and sound: create a sample project, then **Build and Run**.
3. Engine license choice (`docs/LICENSING.md`).
4. Permission to install build tools in WSL, to check a Linux build.

Next engineering: Milestone 7, gameplay systems (native gameplay API, prefabs, events, timers,
save data). Start with the API contract in `runtime/common`, since the editor preview and the
PS2 runtime must run the same game code.

Queued for Milestone 8, from the benchmarks: spatial partitioning and batched submission (1,500
entities cost 10.7 ms of EE work), then VU1 scheduling if a console shows it matters.
