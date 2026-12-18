# Performance profiling

## Tools

| Tool | What it tells you |
|---|---|
| `p2cook budget` | Calculated cost: memory, textures, per-scene first frame |
| **PS2 Budget** window | The same, plus warnings and a Profiler tab |
| **Profiler** tab | Frame and EE time per second, percentiles, late frames, counters, reported by the game |
| `P2EPERF.TXT` | Written on SELECT+START beside `GAME.PAK`; open with **Profiler > Open report** |
| [Benchmarks](benchmarks.html) | Recorded emulator measurements |

## Procedure

1. Pick a profile in **Targets** (2D, balanced 3D, large-world 3D at 30 FPS, custom).
2. Cook and note `tris in view`, quads and texture switches per scene from `p2cook budget`.
3. **F5** Build and Run in PCSX2 with EE console logging on.
4. Visit the busiest room and read the **Profiler** tab. Late frames and the 95th/99th percentile matter more than the average.
5. Change one thing (a texture format, a particle maximum, a pooled enemy count) and repeat.

## Where cost comes from

| Cost | Hint |
|---|---|
| Texture switches | Combine textures; fewer materials |
| Blended meshes, particles | Few large transparent ones |
| Path searches | Ask twice a second, not every step |
| Script loops | There is no heap and nothing interrupts a long loop |
| Card saves | A write stalls about 0.6 s in PCSX2 |

## Honest limits

VU1 and GS busy time are not measured. Emulator timing is not console timing. Triangle and similar targets are project targets, not console limits.

## Verification

From the budget tools guide. The profiler was not run for this page.

## Next

[Check your PS2 budgets](check-budgets.html).
