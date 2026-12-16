# M-027 first-person controller update cost

Worker branch `johnson-cooper/mercury-fps-cost`, clean base `609de8e`. The brief
was introduced at `0930185`, an ancestor. Both controller and collision sources
match R-046's `49e2569`. Startup check flags this worktree and branch missing
from WORKERS.md; shared records belong to integration.

## Baseline host measurement

`build/m027/count.ps1 base` builds a temporary GCC host harness around the
existing `tests/emulator/walkthrough.c` pad driver and a host-cooked Relay
Station PAK. Instrumentation lives only in a generated copy of fps.c. It counts
each slide/ground attempt and each query by call site, including retries, then
sums each result's visited cells and candidates. The base finished in 1,711
ticks, 3 cells collected, no respawn and one restart, as in R-046. It spent
3,422 movement sweeps, 1,667 ground rays and 3,260 clearance sweeps in 1,711
substeps. Clearance accounts for 48.8% of the sphere queries and 99,424 of
205,410 sphere candidate references. Host counts do not attribute EE time or
rule out costs from the other merged milestones.

Next optimize the query internals while preserving all clearance sweeps and
then compare the same host walkthrough and run CTest and PS2Build. No
uncommitted source changes. Host artifacts are under build/m027 and
build/Testing.

## Candidate and comparison

The host comparison swaps only fps.c and collision.c while retaining the
same current runtime, PAK and pad driver. The `fed192d` pair, the merged
baseline pair and the candidate all produce identical waypoint logs and
finish on update 1,711. The `fed192d` check confirms the added clearance
queries are from the collision follow-up. It does not assign the entire EE
regression to those queries.

| Query | Calls per 1,711 substeps, base and candidate | Calls per substep | Grid cells | Reported candidates | Static triangle tests before | Static triangle tests after |
|---|---:|---:|---:|---:|---:|---:|
| Movement sweep | 3,422 | 2.000 | 5,492 | 105,986 | 102,564 | 80,272 |
| Ground ray | 1,667 | 0.974 | 1,667 | 32,395 | 30,728 | 30,728 |
| Upward clearance sweep | 3,260 | 1.905 | 5,164 | 99,424 | 96,164 | 75,444 |

The `fed192d` pair also calls 3,422 movement sweeps and 1,667 ground rays,
and calls zero clearance sweeps. Static tests in the table count entries
to `cast_triangle` before its swept bounds rejection. Reported candidates
still count all grid references, including repeats, plus enabled boxes.
In the candidate there are 43,012 fewer triangle tests overall (18.7%).

Illustrative host query timing from `python build/m027/timing.py`, 25 runs
per version in rotating order, GCC 15.3 x86-64 and CLOCK_MONOTONIC around
each call. The median summed query time per whole walkthrough was 0.929 ms
for the `fed192d` pair, 2.610 ms for the baseline, and 1.943 ms for the
candidate. The baseline per-category medians were 1.124 ms movement,
0.498 ms ground rays and 0.997 ms clearance. The candidate medians were
0.796 ms, 0.447 ms and 0.700 ms respectively. This includes timer and
instrumentation overhead and is a host comparison only.

### Why the optimization preserves checks

Each nonlegacy cast uses a 128-byte call-local bitset to remember tested
indices below 1024. Every accepted index was validated and tested against the
same geometry, start, displacement, radius and filter earlier in that cast.
The best distance only decreases. Its AABB, plane interval and contact time
culls can reject more candidates as the interval contracts, so revisiting an
identical triangle cannot discover a newly eligible hit. Tie precedence still
compares distinct indices, and legacy casts keep their original visit order
and tie behavior. Indices outside the bitset take the original per-reference
path. The bitset is cleared for each cast.

The per-candidate bounds formulas use the same current best distance and are
recomputed only when it changes. Testing Y first cheaply rejects surfaces
above or below the swept sphere. Integer magnitude validation checks the
same binary32 endpoint and excludes all nonfinite encodings. The expanded box
slab test now runs before the closest-point calculation, which is used only
when slab entry is zero. All existing position checks in fps.c still run.

Added a four-cell duplicate fixture that checks the nearer hit, distinct
indices across bitset words, ties, reverse direction and public counts. Added
a 0.8% ramp under a static ceiling. At nominal walking speed the ramp rises
less than a millimetre per frame. The walker climbs until it meets the ceiling
and remains grounded without exceeding the existing 1 mm clearance skin,
allowing 0.1 mm for fixture arithmetic.

### Verification

- MSVC 19.44 Release, `cmake --build build --config Release --parallel 4`
  and `ctest --test-dir build -C Release --output-on-failure` with
  `P2E_BUILD_EDITOR=OFF`. Baseline 22/22 (70.53 s), candidate 22/22 (9.15 s).
  Both durations include fixture setup and test I/O. Editor-enabled run
  underway through `build/m027/editor-config.log`, `editor-build.log` and
  `ctest-editor.log`.
- Staged the default runtime with `stageRuntime('build/m027/ps2')`
  from tests/emulator/stage.mjs, copied runtime/ps2/staged.yaml to ps2.yaml,
  and ran `ps2build build --toolchain gcc` in the stage. PS2Build
  v2026.11.11 linked `build/m027/ps2/build/bin/game.elf` without warnings.
  EE size 305,780 text, 268,316 data, 10,394,660 BSS bytes. SHA-256
  `DB5E3A088E9C2E09F492C50C43925A7E603F3268FEA5435CCB1DD2F554402C96`.
- Coordinator walkthrough and acceptance pending. Console validation
  remains pending. No emulator was started or contacted.
