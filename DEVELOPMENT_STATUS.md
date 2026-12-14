# Development status (2026-12-13)

Milestone 0 done. The editor-to-PS2 slice works **in PCSX2**: Build and Run produces an ELF and
`GAME.PAK` that draw the same scene as the desktop Game view. **Nothing has run on a console.**

| Area | State |
|---|---|
| Isolated PCSX2 instances and MCP proxy | Implemented; tested with PCSX2 |
| Shared runtime and cooked format | Implemented; tested on desktop (incl. ASan) and in PCSX2 |
| Cooker (PNG/BMP/TGA/JPEG, OBJ) | Implemented; tested on desktop (only OBJ and TGA import have tests) |
| Desktop editor | Implemented basics; tested on Windows only |
| Build and Run | Implemented; tested in PCSX2 |
| PS2 scene rendering (textured meshes, sprites, VU1 path, EE clipping) | Tested in PCSX2 |
| PS2 pad input | Connects in PCSX2; button and stick response not exercised |
| macOS, Linux | Not built |
| Physical hardware | Not tested |

Last check (merge of T-003, Windows, MSVC Debug, PS2Build GCC): `ctest` 2/2; still-scene capture
of PCSX2 (software GS) against `p2e_editor --screenshot --game`: same clear colour, cube bounds
within one pixel at 640x448, 0.50% of pixels differ by more than 48 levels (this includes an
emulator on-screen message). The comparison is a manual step, not an automated test.
