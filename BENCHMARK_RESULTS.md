# Benchmark results

No hardware measurements. The figures below are **PCSX2 timings** (software GS, 2026-12-14);
they compare two versions of the renderer and say nothing about console speed.

| Scene | GIF quadwords before / after | `submit_us` before / after |
|---|---|---|
| Platformer level 1 | 1,228 / 171 | 1,078 / 118 |
| Platformer level 2 | 1,426 / 193 | 1,246 / 128 |
| Dense, 4,480 quads | 80,959 / 9,056 | 69,977 / 4,659 |
| Starter (cube and badge) | 48 / 35 | 57 / 43 |

Before: `0b31d8f` (quads through the triangle path). After: batched GS sprites (`a837efd`).
Method: `docs/HARDWARE_VALIDATION.md`.

## 3D renderer, Relay Station (PCSX2 only, 2026-12-14)

Software GS, retail memory, NTSC. Medians of nine one-second samples from the
`start` and `hall` fixtures of `tests/emulator/compare.mjs` (spins and movers
stopped). "Old" is the renderer at merge `ae26368`, which drew no lighting, fog,
vertex colour or culling, so it did less work per triangle.

| View, build | `submit_us` | `gs_wait_us` | `frame_us` | Triangles drawn |
|---|---:|---:|---:|---:|
| Start, old | 11,852 | 12 | 16,684 (60 FPS) | 4,481 |
| Start, VU1 | 1,666 | 246 | 16,684 (60 FPS) | 2,136 |
| Start, EE only | 19,718 | 27 | 33,366 (30 FPS) | 2,136 |
| Hall, old | 16,395 | 3 | 33,366 (30 FPS) | 1,987 |
| Hall, VU1 | 1,163 | 138 | 16,684 (60 FPS) | 1,009 |
| Hall, EE only | 10,880 | 10 | 16,684 (60 FPS) | 1,009 |

EE time building the chain (`ee_us`) against doing all per-vertex work
(EE only): 1,291 against 19,338 µs at the start view (5,012 triangles
submitted) and 796 against 10,520 µs in the hall (2,796 submitted).

PCSX2 does not time VU1 or the GS as a console does, so `gs_wait_us` is **not**
VU1 run time. A static count of the scheduled microprogram gives roughly 400
cycles for a drawn unlit triangle and 120 for a culled one, about 1.2 million
cycles or 4 ms at 294.912 MHz for the start view. That is an estimate with no
allowance for XGKICK stalls; measure it on a console.
