# Development status (2026-12-14)

**Milestone 5 (3D) is in progress**: it works on desktop, but the PS2 renderer does not yet
apply materials, lighting or fog. The text and table below describe Milestones 0 to 4 unless a
row says otherwise.

Milestones 0, 3 and 4 done, 3 and 4 **in PCSX2 only**. The sample platformer plays in the
editor and on the emulated PS2 with sound, level changes and HUD. **Nothing has run on a
console, and no one has yet listened to the PS2 audio or played it with a real pad.**

| Area | State |
|---|---|
| Isolated PCSX2 instances and MCP proxy | Implemented; tested with PCSX2 |
| Shared runtime, cooked format 2 (scenes, tilemaps, sound) | Implemented; unit tests including ASan fuzzing (ASan run before the merges) |
| 2D gameplay: tile collision, player, triggers, camera, animation, text | `test_core` plays both levels; PCSX2 replay goes level 1, level 2 and back |
| Cooker (PNG/BMP/TGA/JPEG, OBJ, WAV to SPU2 ADPCM) | Implemented; PNG, BMP and JPEG have no tests |
| Editor: tilemap painting, 2D view, inspectors, scenes | Painting, erase, fill, undo and dragging checked with scripted drags on Windows |
| Editor Play: keyboard, level transitions | Transition checked on Windows; gamepad and sound output not verified |
| Build and Run | Tested in PCSX2 with the platformer |
| PS2 2D renderer (batched GS sprites) | 12 emulator cases pass on the merged build |
| PS2 audio (libsd, music and effects) | Sounds verified in SPU2 memory; key-on evidence from the audio worker's probes |
| PS2 pad | Connects in PCSX2; gameplay driven by injected input, not by a controller |
| PS2 USB/memory-card boot, memory tracking, hardware package | Passing in PCSX2 (worker run, T-006) |
| 3D: format 3, collision, first-person play, glTF, baking, demo | Tested on desktop (`ctest`, ASan core tests, editor screenshots) |
| 3D on PS2 | Geometry runs at 60 FPS in PCSX2 through the editor export; no lighting or fog yet (T-007) |
| macOS, Linux | Not built |
| Physical hardware | Not tested |

Latest check (2026-12-14, `4be9dfb`, format 3 and T-006, before the new 3D renderer): staged PS2
build with 0 warnings; in PCSX2 the platformer, starter, VU, alpha, rotate, near, missing and
corrupt PAK, transforms, dense, round trip and restart cases all passed.

Earlier full check (Windows, MSVC Debug, PS2Build GCC, merge `1b8ccab`): `ctest` 2/2; PS2 build from the
staged template; emulator cases platformer, starter, VU, alpha, rotate, near, missing and corrupt
PAK, transforms, dense, round trip and restart all passed (the EE-only build was not rerun);
all five platformer sounds found in SPU2 memory; editor Build and Run without runtime errors.
Emulator results are not hardware results.
