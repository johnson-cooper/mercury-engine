# Development status (2026-12-14)

Milestones 0 and 3 done (3 in PCSX2). Milestone 4, the 2D engine, is in progress: it is
complete in the editor on desktop, and on PS2 the platformer draws correctly in PCSX2 but
**has no sound yet**, and its gameplay has not been driven with a pad. **Nothing has run on
a console.**

| Area | State |
|---|---|
| Isolated PCSX2 instances and MCP proxy | Implemented; tested with PCSX2 |
| Shared runtime, cooked format 2 (scenes, tilemaps, sound) | Implemented; unit tests including ASan fuzzing |
| 2D gameplay: tile collision, player, triggers, camera, animation, text | Tested on desktop by playing both sample levels in `test_core` |
| Cooker (PNG/BMP/TGA/JPEG, OBJ, WAV to SPU2 ADPCM) | Implemented; PNG, BMP and JPEG have no tests |
| Sample platformer (two levels, generated art and sound) | `p2cook new <dir> <name> platformer` or New project |
| Editor: tilemap painting, 2D view, inspectors, scenes | Painting, erase, fill, undo and dragging checked with scripted drags on Windows |
| Editor Play: keyboard, level transitions | Transition checked on Windows; gamepad and sound output not verified |
| Build and Run | Tested in PCSX2 with the platformer |
| PS2 2D renderer (batched GS sprites) | First part merged; picture checked in PCSX2; worker tests pending |
| PS2 audio | Silent placeholder; T-005 in progress |
| macOS, Linux | Not built |
| Physical hardware | Not tested |

Last check (Windows, MSVC Debug, PS2Build GCC): `ctest` 2/2, also `core` under
AddressSanitizer; Build and Run of the platformer in PCSX2 (software GS) showed the first
level at 60 FPS with no runtime errors. Emulator results are not hardware results.
