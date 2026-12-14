# Benchmarks

**Measured in PCSX2, not on a console.** PCSX2 does not time VU1 or the GS, and its EE timing
is an approximation: compare rows with each other and after changes, not with hardware.

`node tools/benchmarks/run.mjs <p2cook>` generates the scenes, runs each in this worktree's
private instance and prints this table (medians of eight one-second windows; "max" is the
worst frame). The scenes are also in the hardware test package, under `P2EBENCH`.

## 2026-12-14, Milestone 8 against Milestone 7, NTSC, retail memory, software GS

| Scene | Work before, ms | Work after, ms | Update ms | Submit ms | GS wait ms | Triangles drawn | Texture KiB |
|---|---|---|---|---|---|---|---|
| 01_baseline | 0.12 | 0.11 | 0.02 | 0.06 | 0.00 | 2 | 32 |
| 02_triangles_8k | 1.69 | 0.69 | 0.03 | 0.15 | 0.48 | 3440 | 32 |
| 03_triangles_23k | 3.99 | 1.85 | 0.05 | 0.35 | 1.44 | 10815 | 32 |
| 04_clipping | 0.51 | 0.46 | 0.03 | 0.32 | 0.09 | 1400 | 32 |
| 05_fill | 0.11 | 0.11 | 0.03 | 0.06 | 0.00 | 0 | 32 |
| 06_sprites | 3.52 | 3.40 | 0.82 | 2.56 | 0.00 | 0 | 32 |
| 07_textures_ct32 | 0.91 | 0.89 | 0.16 | 0.70 | 0.00 | 0 | 528 |
| 08_textures_indexed | 0.91 | 0.89 | 0.16 | 0.71 | 0.00 | 0 | 280 |
| 09_entities | 10.71 | 5.76 | 3.63 | 1.94 | 0.17 | 1828 | 32 |
| 10_field | (new) | 3.78 | 0.07 | 0.71 | 2.98 | 22994 | 32 |
| 11_field_lod | (new) | 1.70 | 0.07 | 0.76 | 0.85 | 6332 | 32 |

All scenes held 59.9 FPS with no late frames, before and after. Update, submit, GS wait,
triangles and texture columns are the "after" run.

Where the changes came from, as measured on the way:

| Change | Measured effect (PCSX2, work per frame) |
|---|---|
| Cluster culling and cached transforms (shared) | 09: submission 7.4 to 5.4 ms, update 3.2 to 4.7 ms |
| Keeping the sphere of a centred object that only turns | 09: update 4.7 to 3.6 ms |
| Prebuilt VIF1 lists and cheaper per-mesh setup (PS2) | 03: submission 3.3 to 0.35 ms; 09: submission 5.4 to 1.9 ms |
| Levels of detail | 10 against 11: 3.8 to 1.7 ms, 22,994 to 6,332 triangles |

What the table says, in PCSX2:

- Moving entities now cost more to update (3.6 ms for 1,500) than to draw.
- With cheap submission the EE reaches the end of the frame sooner and waits for the GS, so
  "GS wait" rose in 03. Whether a console waits for VU1 or for fill is unknown until measured.
- The LOD scene's picture differs from the full one at a distance by design. The other changes
  keep pictures identical: the 13-view VU1 captures of the submission work match bit for bit.

## Streaming (PCSX2, `tests/emulator/streaming.mjs`)

Two scenes swapped back and forth with streamed music and saves: the longest scene group load
was 33 ms from `host:`, 305 ms from the memory card and 1,063 ms from the emulated USB stick;
no stream underruns. PCSX2 does not reproduce a real stick's or card's seek and read times.
