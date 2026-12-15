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
