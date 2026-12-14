# Current task

No worker task is open. **Milestone 5 (3D engine) is merged and passes in PCSX2**; T-006 and
T-007 are closed.

Needs the user:
1. Play in PCSX2 with a pad and sound: in the editor, create a first-person project, then
   **Build and Run** (and the platformer the same way).
2. A physical PS2 test: `node tools/hardware/package.mjs`, then its `CHECKLIST.md`. This is the
   first chance to measure VU1 and GS time.
3. Engine license choice (`docs/LICENSING.md`).
4. Permission to install build tools in WSL, to check a Linux build.

Next engineering, in order:
1. 8/4-bit palettised textures: the frame and depth buffers leave 1,296 KiB for textures.
2. Milestone 6 budget tools: console telemetry in the editor, warnings linked to objects,
   repeatable benchmarks.
3. VU1 scheduling, if a console shows the 4 ms estimate matters.
