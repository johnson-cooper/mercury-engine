# Current task

**Milestone 5 (3D engine), in progress.**

Done and on `ps2game-engine`: cooked format 3, shared collision, first-person player and draw
code, glTF import and light baking, the Relay Station demo, desktop preview and editor controls
(`515b2d6`, `952af64`, `dfcc2d6`); PS2 USB/card boot and memory tracking (T-006, `ae26368`).

Open: **T-007**, the PS2 renderer for format 3, on branch `codex-ps2-runtime`. Until it merges,
the console draws the demo unlit and without fog.

After T-007 reports: review and merge it, build from `ps2.yaml` and the staged template, run the
emulator cases (2D ones included: the format changed), play the demo in PCSX2, compare with the
editor, export through the editor, then update status, known issues and benchmarks.

Needs the user (does not block engineering):
1. Listen and play in PCSX2 with a pad: platformer and first-person demo.
2. A physical PS2 test (`docs/HARDWARE_VALIDATION.md`; `node tools/hardware/package.mjs`).
3. Engine license choice (`docs/LICENSING.md`).
4. Permission to install build tools in WSL, to check a Linux build.

Later: 8/4-bit palettised textures (GS memory is the tightest budget).
