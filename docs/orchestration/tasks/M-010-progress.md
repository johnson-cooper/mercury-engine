# M-010 collision queries and FPS movement

Branch `johnson-cooper/mercury-collision`, clean base
`bdd764e95f4a4825566c4f326c54adbd7b17666e` (PAK 6 accepted).
The initial `node tools/orchestration/check.mjs` flagged the two newly dispatched
branches and worktrees missing from WORKERS.md. Shared records belong to integration.

## Plan and bounds

Keep the PAK, world arena, moving AABBs, two-sided static triangles, legacy calls
and sampled FPS body. Clip casts to the grid and walk closed row spans, including
both neighbours at boundaries. Measure cells and narrow-phase candidates.
Use a sphere sweep over the full motion of each sampled centre. Select walkable
hits before reducing to the nearest. Retain fixed substeps for stairs and grounding.
No new runtime storage outside bounded call-local scratch.

## Windows host reproduction

From this worktree, using the integration build's pinned dependency sources read-only.

```powershell
$env:TEMP = $env:TMP = "$PWD\build\tmp"
$env:Path = "C:\Program Files\CMake\bin;$env:Path"
New-Item -ItemType Directory -Force build/tmp
$deps=(Resolve-Path ../ps2game-engine/build/_deps).Path
cmake -S . -B build -DP2E_BUILD_EDITOR=OFF "-DFETCHCONTENT_SOURCE_DIR_JSON=$deps/json-src" "-DFETCHCONTENT_SOURCE_DIR_STB=$deps/stb-src" "-DFETCHCONTENT_SOURCE_DIR_CGLTF=$deps/cgltf-src"
cmake --build build --config Release --target p2e_tests --parallel 1
ctest --test-dir build -C Release -R '^core\.(collision|firstperson|replay)$' --output-on-failure
```

PS2Build and private PCSX2 checks belong to the coordinator. Console validation
is pending.

## Baseline

MSVC 19.44.35228.0 x64 Release passed 3/3 in 18.12 s, including the old
B-003 bug assertions. Next implement the query path in collision.c and query.h
with direct tests in test_collision.cpp. Nothing uncommitted.

## Ray and segment traversal

Added `runtime/common/include/p2e/query.h`, shared casts in
`runtime/common/src/collision.c` and cooked fixtures in
`tests/unit/core/test_collision.cpp`. The three focused tests passed again
in 25.13 s. Both diagonal endpoints lie outside opposite corners. The old
rectangle necessarily visits all cells and all indices in these floor + cube
scenes. The new calls count actual cell visits and triangle tests, including
repeated references. See `build/Testing/Temporary/LastTest.log`.

| Grid | Rectangle cells | Traversal cells | Rectangle candidates | Traversal candidates |
|---|---:|---:|---:|---:|
| 21 x 21 | 441 | 61 | 2048 | 304 |
| 128 x 128 | 16384 | 382 | 67156 | 1624 |

Closed boundaries may cost extra visits for axis-aligned casts (42 cells
instead of 21 along a 21-row internal boundary). Next add sphere casts and
FPS movement. No uncommitted changes.

## Swept sphere

Ray/segment commit `586da76` is the base for the sweep. Added
`p2e_query_sphere` to the same three files. Expanded row slabs cover the swept
radius. Narrow phase uses an offset face, finite edge cylinders and vertex
spheres. Stationary queries include initial touch. Moving ones select opposing
contacts, allowing separation and sliding. A box is sampled at its current
transform. MSVC focused tests passed 3/3 in 25.90 s, including both masks,
starting contacts, edges, vertices and a near miss inside an expanded AABB.
Next use the queries in fps.c and update the B-003 expectations. Nothing
uncommitted.

## FPS integration

Against `d06b0f5`, fps.c now sweeps each of the two existing samples, recasts
the slide for at most three passes per substep and drops any unchecked remainder.
Existing overlap correction runs once before the substeps. Ground selection
requires normal.y >= 0.6 before accepting a best hit. The revised fixtures
require floor support at 55/60/70 degrees for 600 frames and a stop from either
side at 100 units/s, including radius 0.05 at 1/60 s, moving boxes, and the 0.2 s
static-wall stress step. Walkable ramps, corner jitter, first-person checks,
replay and 2D expectations are retained.

The first focused run passed firstperson and replay but failed both new moving-box
rushes. Rounding of the expanded face put the squared start distance just above
radius squared while slab entry was zero. Added a zero-time tolerance for this
case and direct non-binary-radius touches. The focused rerun passed 3/3 in
16.16 s. Strict GCC host C99 compilation also passed. Next check falling
on a steep face and finish verification. Nothing uncommitted.

## Falling on a slope and final checks

Added a stationary drop onto the 60-degree ramp. The new fixture failed against
`e9cf1a9` with `ctest --test-dir build -C Release -R '^core\.collision$' --output-on-failure`.
Cancelling vertical displacement on steep contact could leave the walker suspended.
Projecting the remaining gravity along the face after rejecting uphill input lets
the walker reach the supporting floor. Rebuilt and ran the focused commands above.
MSVC Release passed 3/3 in 16.35 s (firstperson 3.31 s, replay 5.21 s, collision
7.41 s). These are host test durations including cooking and fixture I/O.
The two grid counts reproduced. No change to the replay or first-person tests.

Strict C99 compilation, GCC 15.3.0 x86_64-pc-cygwin, also passed:

```powershell
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fstack-usage -Iruntime/common/include -c runtime/common/src/collision.c -o build/collision.o
gcc -std=c99 -pedantic -Wall -Wextra -Werror -O2 -fstack-usage -Iruntime/common/include -c runtime/common/src/fps.c -o build/fps.o
Get-Content build/collision.su,build/fps.su
git diff --check bdd764e
```

The host .su files report only static frames (largest 544 bytes for cast,
400 for p2e_fps_update, 224 for round_feature and closest_on_triangle).
These are individual host frames, not a call-chain or EE stack measurement.

### Limits and verification scope

- Each cast uses local scalar and three-component scratch, no heap, recursion,
  grid-sized storage or PAK changes. A ray walks at most the grid width plus
  constant overhead per row, including both sides of boundaries. A wide
  sphere can touch all 128 x 128 cells. Each cell is visited at most once,
  at most 131072 static references and 64 enabled boxes per query.
  Per shape at most 3 edges and 3 vertices for a triangle or 12 and 8 for a box.
- The controller keeps up to 32 substeps, up to six sphere sweeps and a
  ground ray per substep, plus up to six initial overlap corrections per tick.
  This preserves the two sample heights. Small geometry entirely between the
  sample spheres and relative motion of boxes between ticks are outside this
  model. The ray and sphere APIs use float arithmetic with the input bounds
  in query.h. Very long casts and nearly grazing hits remain precision-sensitive.
- No emulator, PS2 build, hardware run or independent review in this worker.
  Next step is coordinator review and validation on integration. Worker checks
  of `node tools/orchestration/check.mjs` see the base WORKERS.md and STATUS.md
  lagging new worktrees and task commits. The coordinator owns their updates.
  No uncommitted changes.

## M-023 follow-up on fed192d

Read the revised M-010 brief at `df0053a` and the review at `a01d33f`.
All seven findings and the low-ceiling case reproduced with the reviewer's
local probe. The build uses the same environment and worktree as above.

```powershell
gcc -std=gnu99 -Wall -Wextra -Werror -O2 -Iruntime/common/include -Iruntime/common/src ../mercury-collision-review/build/m023/probe.c runtime/common/src/collision.c runtime/common/src/fps.c -o build/m023.exe; if ($LASTEXITCODE -eq 0) { .\build\m023.exe }
cmake --build build --config Release --target p2e_tests --parallel 1; if ($LASTEXITCODE -eq 0) { ctest --test-dir build -C Release -R '^core\.collision$' --output-on-failure }
```

New test_collision.cpp fixtures against the original candidate failed 154
checks, including the repeated ungrounded frames. The translated moving
wall probe reached x=4115.94971 at dt=0.2, both floor probes stayed at
-0.300000072 and the step put the head at 1.9000001 under a 1.8 ceiling.
Next correct the query cases, then the support and clearance cases.
Only the failing regressions and this report are committed at this step.

## M-023 query changes after 41eaf71

The GCC probe above now gives translated face entries at fractions
0.00004882738 (radius 0.05) and 0.00004881620 (0.30), and both wall
steps stop at 4095.94971 (the box face itself rounds one float below 4096).
The direct shallow segment/sweep fractions are 0.5/0.25. The large triangle
outside-edge and separating sweeps miss, the segment endpoint hits at 1,
and the new API rejects the extreme-scale cases. Legacy tie normals are
+Y again, while the new API selects -X. Zero-step moving-box support works.
The capped fall and unchecked step still reproduce. Next fix those in fps.c
and run the four host regressions. No other files pending.

## Takeover by the Claude worker (D-018)

Model claude-sonnet-5-5, effort high. Built and tested the untested WIP `5580e72` first.
The four focused tests and the M-023 probe passed, so the capped-fall margin is kept.
Its step rejection (revert the whole substep and stop) was wrong in ways the fixtures did
not cover. New `clearance` fixtures in test_collision.cpp failed 7 checks against it:
a walker froze under an exactly fitting ceiling, under a door lowered onto its head and
against turned walls, could not slide along a low step, and hung after falling onto one.

The fix in fps.c:

- The upward clearance sweep uses radius minus 1 mm, so touching walls and exact fits pass.
  The loader requires radius >= 0.05.
- A refused step undoes the substep, then retries it with x only and then z only.
- If standing still would also be refused (door, lift, rising floor), the walker is already
  squeezed: it rises as far as it can, never ending more than 1 mm below where the substep
  began, and can walk out.

A later `lifted` fixture (floor raised under the walker) failed against my first version of
the fix, which detected squeezing only from a push on the head.

## Disposition of the seven M-023 findings

| # | Disposition | Regression (test_collision.cpp) |
|---|---|---|
| 1 | Fixed in `f372d23`: face time from a local difference, entry axis kept at zero | `queryBoundaries`, `support` translated walls |
| 2 | Fixed: probe lifted by a few ULPs, boundary entry has a face normal, correction checked against the body | `queryBoundaries`, `support`, `clearance` |
| 3 | Fixed in `f372d23`: signed edge tests for face containment | `queryBoundaries` large triangle |
| 4 | Fixed in `f372d23`: finite interval clipped without the legacy `1e-8` shortcut | `queryBoundaries` endpoint and shallow cases |
| 5 | Fixed in `f372d23`: side from the signed distance, `P2E_QUERY_MIN` | `queryBoundaries` |
| 6 | Fixed in `f372d23`: `P2E_QUERY_MAX` envelope returns INVALID, zero-area triangles ignored (query.h) | `queryBoundaries` |
| 7 | Fixed in `f372d23`: legacy reduction order restored, new tie rule kept | `tieNormals` |

The low-ceiling step (preexisting) is fixed and covered by `support` and `clearance`.

## Verification of this tree

MSVC 19.44.35228.0 x64 Release, same configure step as above.

```powershell
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure
```

All 21 tests passed in 85.56 s, including collision (B-003 walls and ramps, corners, 2D
thin tiles), firstperson, replay and platformer. No expectation in them changed.
Identical collision runs took 9.7 to 29.7 s on this shared machine, so host times are not
a performance measure. Ray visit counts are unchanged: 21 x 21 cells 441 -> 61 and
candidates 2048 -> 304, 128 x 128 cells 16384 -> 382 and candidates 67156 -> 1624.
The M-023 probe (command above), strict C99 (`gcc -std=c99 -pedantic -Wall -Wextra -Werror`
on collision.c and fps.c) and `git diff --check bdd764e` passed. Largest host stack frames:
608 (`cast`), 368 (`p2e_fps_update`).

### Limits

- A tick runs at most 35 substep attempts, each up to six sweeps, a ground ray and two
  clearance sweeps, plus at most three standing probes. EE cost is unmeasured.
- Sliding along a refused step is per world axis, so a step face turned off the axes
  stops a walker or slows it more than a wall would.
- A squeezed walker has its feet below the floor and, while squeezed, can walk into a
  low step it would otherwise be refused.
- A walker or visited geometry beyond `P2E_QUERY_MAX` (131072) no longer moves correctly:
  the queries fail closed.
- No PS2Build, emulator or hardware run. The coordinator owns those. No uncommitted changes
  once this report is committed.
