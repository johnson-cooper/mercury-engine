# Benchmarks

**Measured in PCSX2, not on a console.** PCSX2 does not time VU1 or the GS, and its EE timing
is an approximation: compare rows with each other and after changes, not with hardware.

`node tools/benchmarks/run.mjs <p2cook>` generates the scenes, runs each in this worktree's
private instance and prints this table (medians of eight one-second windows; "max" is the
worst frame). The scenes are also in the hardware test package, under `P2EBENCH`.

## 2026-12-14, commit of the Milestone 6 merge, NTSC, retail memory, software GS

| Scene | FPS | Late | Work avg ms | Work max ms | Update ms | Submit ms | GS wait ms | Triangles drawn | Binds | Texture KiB |
|---|---|---|---|---|---|---|---|---|---|---|
| 01_baseline | 59.9 | 0 | 0.12 | 1.34 | 0.02 | 0.07 | 0.00 | 2 | 2 | 32 |
| 02_triangles_8k | 59.9 | 0 | 1.69 | 2.93 | 0.03 | 1.15 | 0.48 | 3440 | 2 | 32 |
| 03_triangles_23k | 59.9 | 0 | 3.99 | 5.24 | 0.05 | 3.36 | 0.55 | 10815 | 2 | 32 |
| 04_clipping | 59.9 | 0 | 0.51 | 1.75 | 0.03 | 0.37 | 0.09 | 1400 | 2 | 32 |
| 05_fill | 59.9 | 0 | 0.11 | 1.34 | 0.03 | 0.06 | 0.00 | 0 | 2 | 32 |
| 06_sprites | 59.9 | 0 | 3.52 | 5.68 | 0.94 | 2.56 | 0.00 | 0 | 2 | 32 |
| 07_textures_ct32 | 59.9 | 0 | 0.91 | 2.29 | 0.18 | 0.70 | 0.00 | 0 | 257 | 528 |
| 08_textures_indexed | 59.9 | 0 | 0.91 | 2.15 | 0.18 | 0.71 | 0.00 | 0 | 257 | 280 |
| 09_entities | 59.9 | 0 | 10.66 | 14.97 | 3.11 | 7.44 | 0.09 | 1828 | 2 | 32 |

"Work" is EE time per frame without the vertical sync wait; a 60 FPS frame has 16.7 ms.
"Triangles" are those drawn: back faces and culled batches are not counted.

What the table says about this runtime, in PCSX2:

- Entity count costs more than triangle count. 1,500 spinning entities, mostly out of view,
  take 10.7 ms (3.1 ms update, 7.4 ms submission): there is no spatial partitioning, and every
  visible mesh is set up on its own. This is the first Milestone 8 target.
- Lit triangles cost the EE little (VU1 does the per-vertex work), but VU1 time is invisible
  here.
- Indexed textures halve the texture memory of the switching scene with the same EE cost.
- The fill scene shows nothing useful in PCSX2: GS fill has to be measured on a console.
