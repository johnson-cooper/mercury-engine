# Development status (2026-12-14)

Milestones 0 and 3 to 5 pass **in PCSX2 only**. The 2D platformer and the 3D first-person demo
play in the editor and on the emulated PS2. **Nothing has run on a console, and no one has yet
listened to the PS2 audio or played with a real pad.** Emulator results are not hardware results.

| Area | State |
|---|---|
| Isolated PCSX2 instances and MCP proxy | Tested in PCSX2 |
| Shared runtime, cooked format 3 | Tested on desktop (`ctest`, core tests under ASan) |
| 2D gameplay | Tested on desktop; 2D emulator cases pass |
| 3D: collision, first-person play, triggers, movers, culling | Tested on desktop; the demo is finished by injected input in PCSX2 |
| Cooker (PNG/BMP/TGA/JPEG, OBJ, glTF/GLB, light baking, WAV to SPU2 ADPCM) | Tested on desktop; PNG, BMP and JPEG have no tests |
| Editor (2D and 3D inspectors, collision volumes, Play, Build and Run) | Tested on desktop by screenshots and scripted drags, Windows only |
| PS2 3D renderer (VU1: transform, light, fog, cull, clip; EE reference) | Tested in PCSX2: 13 viewpoints match the desktop preview, VU1 and EE pictures identical |
| PS2 2D renderer, scene changes | Tested in PCSX2 |
| PS2 audio | Sounds verified in SPU2 memory (before format 3; not rechecked); never heard |
| PS2 pad | Connects in PCSX2; gameplay driven by injected input, not by a controller |
| PS2 USB/memory-card boot, memory tracking, hardware package | Tested in PCSX2 |
| macOS, Linux | Not built |
| Physical hardware | Not tested |

## Latest check (2026-12-14, merge `c34a875` and follow-ups)

Windows, MSVC Release, PS2Build GCC, private PCSX2 instance, software GS, retail memory, NTSC.

- `ctest` 2/2; core tests under ASan 1/1; VU1 layout check.
- Staged PS2 builds (VU1 and EE only): no warnings.
- Emulator: platformer, starter, VU, alpha, rotate, near, missing and corrupt PAK, transforms,
  dense, round trip, restart; 5 boot cases; 3 memory cases; 13-viewpoint picture comparison.
- `walkthrough.mjs`: the first-person demo finished in 1,711 updates with no respawn; the 30
  once-a-second samples all showed `frame_us` 16,684 (60 FPS) and no dropped updates.
- Editor Build and Run of the demo: 60 FPS in PCSX2, lit and fogged.
- `tools/hardware/package.mjs`: builds folders for both samples.
