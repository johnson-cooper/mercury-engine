# Roadmap

Status words: done (tested as stated), partial, not started.

| Milestone | Status | Remaining |
|---|---|---|
| 0 Research and environment | Done | Source-level study of the large desktop engines |
| 1 Minimal PS2 runtime | Partial: GS, loop, pad, timing run in PCSX2 | Memory tracking; hardware test build run on a console |
| 2 Desktop editor | Partial: works on Windows | Build and check macOS and Linux |
| 3 Editor-to-PS2 slice | Done in PCSX2: export, launch and matching picture | Hardware test build run on a console |
| 4 2D engine | Not started | Tilemaps, animation, collision, audio, UI, platformer |
| 5 3D engine | Started: unlit VU1 path for fully visible meshes | VU1 clipping, glTF, lighting, culling, collision, FPS demo |
| 6 Budget tools | Partial: calculated panel | Measured telemetry, warnings linked to objects, benchmarks |
| 7 Gameplay | Not started | Native gameplay API, prefabs, events, saves |
| 8 Optimisation | Not started | |
| 9 Export and distribution | Partial: ELF + PAK | ISO, USB, editor packages, CI |
| 10 Production | Not started | |

Recommended order after Milestone 3: hardware smoke test, palettised textures, gameplay API
(needed before a 2D platformer), then Milestone 4.
