# Development status (2026-12-14)

Milestones 0 and 3 to 10 pass **in PCSX2 and on the desktop only** (with the gaps listed in
`docs/ROADMAP.md`). [Release 0.1.0](https://github.com/johnson-cooper/mercury-engine/releases/tag/v0.1.0) is
published as Mercury Engine under MPL 2.0.
**Nothing has run on a console, and no one has yet listened to the PS2 audio or played with a
real pad.** Emulator results are not hardware results.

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
| PS2 USB, memory card and disc boot, memory tracking, hardware package | Tested in PCSX2 |
| PS2 MMCE boot | Module stack tested in PCSX2; no MMCE file access has run anywhere |
| Export (game folder, ISO) from editor and `p2cook` | Tested on desktop; exported ISO boots in PCSX2 |
| Editor themes, window layouts, toolbar, status bar | Tested by unit tests and screenshots, Windows |
| Portable editor ZIP (`cpack`) | Run from an unpacked folder on the build machine |
| Extensions, project migration, editor log and recovery | Tested on desktop by unit tests and scripted editor runs |
| PS2 crash screen, soak, recovery, benchmark gate | Tested in PCSX2 |
| Bundled compiler (TinyCC) for scripts and C extensions | Tested on Windows, including the released ZIP; Linux by CI only |
| Setup window (install missing tools) | Windows: PS2Build install run into a scratch folder without the SDK download. Linux and macOS installs never run |
| Linux | CI builds, tests and plays; before TinyCC, a packaged editor played a scripted project under Xvfb (WSL) |
| macOS (13.3 or newer, arm64) | Built and unit tested by CI only |
| Website (GitHub Pages) | 21 pages, links checked at build, measured at 320 to 768 px |
| Physical hardware | Not tested |

## Latest check (2026-12-14, Milestone 9)

Windows, MSVC Release, PS2Build GCC, private PCSX2 instance, software GS, retail memory, NTSC.

- `ctest` 4/4 (core, document, ui, compiler); the core test also passes under ASan.
- PS2 builds (VU1, EE only, profiler off, profiler and memory statistics off): no warnings.
- Emulator: VU1 layout, 14 scene cases, indexed pictures, playthrough, boot, memory, profiler,
  saves, scripted sample, streaming, disc, MMCE module stack and saves on it.
- The 13-viewpoint picture comparison failed in the first full run because the new toolbar moved
  the picture it cuts from the editor screenshot. The test now takes the rectangle from the
  editor; all 13 match. One emulator window capture failed once and passed on rerun.
- Benchmarks were not rerun: rendering code did not change since Milestone 8.
- Editor export of the scripted sample to ISO boots from disc at 60 FPS.
- Unpacked editor ZIP: Play and export using its own `runtime/`.
- Hardware package built from commit `b3da4c5`.
