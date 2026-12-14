# Current task

No worker task is open. Milestone 4 (2D engine) is merged and passes in PCSX2; T-004 and
T-005 are closed.

Needs the user:
1. Listen and play in PCSX2: open the platformer project, **Build and Run**, use a pad or
   mapped keys. This covers audible output and real pad input, which no test has.
2. A physical PS2 test (`docs/HARDWARE_VALIDATION.md`).
3. Engine license choice (`docs/LICENSING.md`).
4. Permission to install build tools in WSL, to check a Linux build.

Next engineering, in order:
1. USB/memory-card boot: IOP reset, embedded storage modules, wait for the device.
2. 8/4-bit palettised textures (GS memory is the tightest budget).
3. Milestone 5 3D engine: VU1 clipping, glTF, lighting, culling, collision.
