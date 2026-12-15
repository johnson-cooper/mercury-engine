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
