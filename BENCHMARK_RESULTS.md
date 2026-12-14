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
