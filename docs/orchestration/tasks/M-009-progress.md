# M-009 two 2D actors

## Base and verification plan

Started clean at `257ff0231d243cc72c37a60d3de1afdde498cac6` on
`johnson-cooper/mercury-actors`. Verified with `git status -sb` and
`git rev-parse HEAD mercury/integration`. The initial
`node tools/orchestration/check.mjs` flagged this new worktree and branch
as missing in WORKERS.md. Shared records belong to the coordinator.

Keep the primary controller in the world so scripts, saves, triggers and
camera keep their current view. Add caller-owned slots, a second controller
state, validation before simulation and a shared 1/60 s step. No new arena
allocations or scene data. Check legacy replay byte for byte and add directed
binding, edge, collision and replay tests.

## Baseline

From this worktree in PowerShell use the trace.cpp, head.cpp, trace.cmake
and both.cmake generation blocks in [M-008](M-008-progress.md). The ignored
head.cpp additionally prints `sizeof w` and `p2e_pak_world_memory(&pak)`
to stderr before arena.resize. The two runs with that probe gave the same
stdout as before it. Configured the two traces together.

```powershell
$env:TEMP = $env:TMP = "$PWD\build\tmp"
$cm = 'C:\Program Files\CMake\bin\cmake.exe'
$ct = 'C:\Program Files\CMake\bin\ctest.exe'
$deps = (Resolve-Path ../ps2game-engine/build/_deps).Path
& $cm -S . -B build -DP2E_BUILD_EDITOR=OFF "-DCMAKE_PROJECT_INCLUDE=$PWD/build/both.cmake" `
  "-DFETCHCONTENT_SOURCE_DIR_JSON=$deps/json-src" "-DFETCHCONTENT_SOURCE_DIR_STB=$deps/stb-src" `
  "-DFETCHCONTENT_SOURCE_DIR_CGLTF=$deps/cgltf-src"
$tag = 'before'
& $cm --build build --config Release --parallel 1 | Tee-Object "build/$tag-build.log"
if ($LASTEXITCODE) { throw 'Build failed' }
& build/Release/p2e_tests.exe replay | Set-Content -Encoding ASCII "build/$tag.txt"
if ($LASTEXITCODE) { throw 'Replay failed' }
& build/Release/p2e_headless_tests.exe | Set-Content -Encoding ASCII "build/$tag-head.txt"
if ($LASTEXITCODE) { throw 'Headless failed' }
foreach ($suffix in '.txt','-head.txt') { (Get-Content "build/$tag$suffix" | Where-Object { $_ -like 'hash *' }).Count }
& $ct --test-dir build -C Release --output-on-failure | Tee-Object "build/$tag-ctest.log"
if ($LASTEXITCODE) { throw 'CTest failed' }
```

The initial host build was interrupted and resumed with the same command.
MSVC 19.44.35228.0 Release passed all 21 non-editor tests. The traces contain
12,850 platformer and first-person hashes and 2,016 scripted golden hashes.
The host world was 1,256 bytes and the golden PAK 6 maximum arena 3,984 bytes.
The M-008 staged PS2 builds block with `$tag = 'before'` linked the game
and validated all 42 compile commands. Outputs are in ignored `build/`
and `build/ps2-before/`. No uncommitted source. Next implement the API,
controller changes and host fixtures, then repeat these checks.
