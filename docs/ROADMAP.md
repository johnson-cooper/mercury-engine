# Roadmap

Status words: done (tested as stated), partial, not started.

| Milestone | Status | Remaining |
|---|---|---|
| 0 Research and environment | Done | Source-level study of the large desktop engines |
| 1 Minimal PS2 runtime | Partial: GS, loop, pad, timing, memory tracking run in PCSX2; hardware test package builds | Run it on a console |
| 2 Desktop editor | Works on Windows; builds, tests and plays on Linux; macOS built by CI | Use it on a Mac; Build and Run outside Windows |
| 3 Editor-to-PS2 slice | Done in PCSX2: export, launch and matching picture | Hardware test build run on a console |
| 4 2D engine | Done in PCSX2 (scripted input) | Hearing it and playing with a pad; hardware |
| 5 3D engine | Done in PCSX2 (scripted input): glTF, VU1 lighting, fog, culling, clipping, collision, first-person demo | Playing it with a pad; hardware and VU1 timing |
| 6 Budget tools | Done in PCSX2: budgets, GS inspector, linked warnings, telemetry, benchmarks | Numbers from a console; VU1 and GS time |
| 7 Gameplay | Done in PCSX2: native C scripts, events, timers, pools, prefabs, keyframes, fades, memory card saves, sample game | A real card and console; input actions; skeletal animation (later) |
| 8 Optimisation | Done in PCSX2: faster submission, clusters, LODs, cached transforms, scene loading, per-scene textures, streamed music | VU1 program scheduling, judged on console numbers; hardware |
| 9 Export and distribution | Done on Windows and in PCSX2: game folder and ISO export, USB, card and disc boot, portable editor ZIP, themes and layouts, beginner docs | Reading from a real MMCE device; first CI run; macOS and Linux builds and packages; hardware |
| 10 Production | Done for desktop and PCSX2: soak and leak checks, error and crash recovery, extension API, project migration, benchmark gate, editor polish, docs and website | Hardware compatibility and long runs on a console |

Built-in components cover common cases; project code uses the [gameplay API](GAMEPLAY.md).
Palettised textures, planned earlier as a separate step, came with Milestone 6.
