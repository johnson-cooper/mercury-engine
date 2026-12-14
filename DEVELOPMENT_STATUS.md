# Development status (2026-12-14)

Milestones 0 and 3 to 8 pass **in PCSX2 only**. The 2D platformer, the 3D first-person demo and
the scripted sample play in the editor and on the emulated PS2, and the editor reports what a
project costs and what the running game measures. **Nothing has run on a console, and no one has
yet listened to the PS2 audio or played with a real pad.** Emulator results are not hardware
results.

| Area | State |
|---|---|
| Isolated PCSX2 instances and MCP proxy | Tested in PCSX2 |
| Shared runtime, cooked format 5 (scene groups, LODs, clusters) | Tested on desktop (`ctest`, core tests under ASan); emulator suite passes with whole-file loading |
| PS2 scene loading, per-scene textures, streamed music | Tested in PCSX2 (`host:`, USB, memory card) |
| PS2 mesh submission (prebuilt VIF1 lists) and LODs | Tested in PCSX2; VU1 time not measurable |
| Native C scripts, events, timers, pools, keyframes, fades | Tested on desktop; the sample is played on the PS2 build in PCSX2 |
| Memory card saves (two files per slot, CRC, recovery) | Tested on desktop with injected faults, and in PCSX2 over cold boots and card errors |
| Prefabs (editor-side instances) | Tested on desktop |
| 2D gameplay | Tested on desktop; 2D emulator cases pass |
| 3D: collision, first-person play, triggers, movers, culling | Tested on desktop; the demo is finished by injected input in PCSX2 |
| Cooker (PNG/BMP/TGA/JPEG, OBJ, glTF/GLB, light baking, WAV to SPU2 ADPCM) | Tested on desktop; PNG, BMP and JPEG have no tests |
| Indexed textures (PSMT4, PSMT8) | Tested on desktop; pictures identical to 32-bit in PCSX2 |
| Budget analysis, warnings, performance targets, `p2cook budget` | Tested on desktop |
| Editor (inspectors, scripts in Play, Build and Run, PS2 Budget window) | Tested on desktop by screenshots and scripted drags, Windows only |
| Live telemetry from Build and Run into the editor | Tested in PCSX2 |
| `P2EPERF.TXT` report on SELECT+START | Tested in PCSX2 (`host:`) by injected input |
| PS2 3D renderer (VU1: transform, light, fog, cull, clip; EE reference) | Tested in PCSX2: 13 viewpoints match the desktop preview, VU1 and EE pictures identical |
| PS2 2D renderer, scene changes | Tested in PCSX2 |
| Benchmark suite (11 scenes) | Run in PCSX2 at Milestone 8: all hold 60 FPS (`docs/BENCHMARKS.md`) |
| PS2 audio | Sounds verified in SPU2 memory (before format 3; not rechecked); never heard |
| PS2 pad | Connects in PCSX2; gameplay driven by injected input, not by a controller |
| PS2 USB/memory-card boot, memory tracking, hardware package | Tested in PCSX2 |
| macOS, Linux | Not built |
| Physical hardware | Not tested |

## Latest check (2026-12-14, Milestone 8)

Windows, MSVC Release, PS2Build GCC, private PCSX2 instance, software GS, retail memory, NTSC.

- `ctest` 2/2 (the core test also passed under ASan when format 5 landed).
- PS2 builds (VU1, EE only, profiler off, profiler and memory statistics off): no warnings.
- Emulator: VU1 layout, 14 scene cases, 13-viewpoint picture comparison, indexed pictures,
  playthrough, boot, memory, profiler, saves, scripted sample, and the new streaming test.
- Benchmarks: 11 scenes (`docs/BENCHMARKS.md`).
- Editor Build and Run of the scripted sample ran at 60 FPS.
- Hardware package built from commit `67a41b4`; its scripted sample boots in PCSX2.
