# Roadmap

Status words: done (tested as stated), partial, not started.

| Milestone | Status | Remaining |
|---|---|---|
| 0 Research and environment | Done | Source-level study of the large desktop engines |
| 1 Minimal PS2 runtime | Partial: GS, loop, pad, timing, memory tracking run in PCSX2; hardware test package builds | Run it on a console |
| 2 Desktop editor | Partial: works on Windows | Build and check macOS and Linux |
| 3 Editor-to-PS2 slice | Done in PCSX2: export, launch and matching picture | Hardware test build run on a console |
| 4 2D engine | Done in PCSX2 (scripted input) | Hearing it and playing with a pad; hardware |
| 5 3D engine | In progress: glTF, cooked geometry, materials, lighting, culling, collision and the first-person demo work on desktop | PS2 renderer for materials, lighting, fog and VU1 clipping |
| 6 Budget tools | Partial: calculated panel | Measured telemetry, warnings linked to objects, benchmarks |
| 7 Gameplay | Started: built-in player, trigger and mover components | Native gameplay API, prefabs, events, saves |
| 8 Optimisation | Not started | |
| 9 Export and distribution | Partial: ELF + PAK; USB and card boot in PCSX2 | ISO, editor packages, CI |
| 10 Production | Not started | |

Milestone 4 uses built-in components; a native gameplay API (user C code) is Milestone 7.
Recommended after Milestone 4: hardware smoke test, palettised textures, then Milestone 5.
