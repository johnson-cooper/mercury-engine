# Development status (2026-12-13)

Milestone 0 done. Milestones 1-3 in progress: the editor exports and launches a PS2 ELF, but
**the PS2 runtime does not draw the scene yet** (it runs the T-002 probe). See `docs/ROADMAP.md`.

| Area | State |
|---|---|
| Isolated PCSX2 instances and MCP proxy | Implemented; tested with PCSX2 |
| Shared runtime and cooked format | Implemented; tested on desktop (incl. ASan), compiles under PS2Build |
| Cooker (PNG/BMP/TGA/JPEG, OBJ) | Implemented; tested on desktop (image import paths untested) |
| Desktop editor | Implemented basics; tested on Windows only |
| Build and Run | Implemented; tested in PCSX2 with the probe |
| PS2 GS probe and pad | Tested in PCSX2 |
| PS2 scene rendering | In progress (T-003) |
| macOS, Linux | Not built |
| Physical hardware | Not tested |
