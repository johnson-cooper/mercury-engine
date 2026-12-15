# M-008 world split

Started on a clean `johnson-cooper/mercury-world-split` worktree at the dispatch
tip of `mercury/integration`, `bdd764e95f4a4825566c4f326c54adbd7b17666e`.
Checked with `git status -sb` and `git rev-parse HEAD mercury/integration`.
At dispatch `node tools/orchestration/check.mjs` flagged the newly created
M-008 and M-010 branches and worktrees missing from the coordinator's WORKERS.md.

## Replay comparison

Run from the worktree root in Windows PowerShell. Reused the integration
checkout's dependency sources read-only. CMake compiles copies of the two
tests from ignored `build/` with one print after each state hash. Each line
identifies fill byte, step and hash. The tests use a fresh arena for each
fill and restart step numbering for each run. Keep these compiler-specific
outputs local as required by `tests/unit/support/state.hpp`.

```powershell
$env:TEMP = $env:TMP = "$PWD\build\tmp"
$cm = 'C:\Program Files\CMake\bin\cmake.exe'
$ct = 'C:\Program Files\CMake\bin\ctest.exe'
New-Item -ItemType Directory -Force build/tmp | Out-Null
$deps = (Resolve-Path ../ps2game-engine/build/_deps).Path
$replay = Get-Content -Raw tests/unit/core/test_replay.cpp
$replay.Replace('out.trace.push_back(stateHash(w));',
  'out.trace.push_back(stateHash(w)); std::printf("hash %u %zu %016llx\n", (unsigned)fill, out.trace.size(), (unsigned long long)out.trace.back());') |
  Set-Content -Encoding ASCII build/trace.cpp
@'
function(trace_replay)
  get_target_property(src p2e_tests SOURCES)
  list(REMOVE_ITEM src tests/unit/core/test_replay.cpp)
  set_property(TARGET p2e_tests PROPERTY SOURCES ${src} ${CMAKE_BINARY_DIR}/trace.cpp)
  target_include_directories(p2e_tests PRIVATE tests/unit/core)
endfunction()
if(PROJECT_NAME STREQUAL "mercury_engine")
  cmake_language(DEFER CALL trace_replay)
endif()
'@ | Set-Content -Encoding ASCII build/trace.cmake
& $cm -S . -B build -DP2E_BUILD_EDITOR=OFF "-DCMAKE_PROJECT_INCLUDE=$PWD/build/trace.cmake" `
  "-DFETCHCONTENT_SOURCE_DIR_JSON=$deps/json-src" "-DFETCHCONTENT_SOURCE_DIR_STB=$deps/stb-src" `
  "-DFETCHCONTENT_SOURCE_DIR_CGLTF=$deps/cgltf-src"
if ($LASTEXITCODE) { throw 'Configure failed' }
$tag = 'before'
& $cm --build build --config Release --parallel 1 | Tee-Object "build/$tag-build.log"
if ($LASTEXITCODE) { throw 'Build failed' }
& build/Release/p2e_tests.exe replay | Set-Content -Encoding ASCII "build/$tag.txt"
if ($LASTEXITCODE) { throw 'Replay failed' }
(Get-Content "build/$tag.txt" | Where-Object { $_ -like 'hash *' }).Count
$headless = Get-Content -Raw tests/unit/test_headless.cpp
$headless.Replace('trace.push_back(stateHash(w));',
  'trace.push_back(stateHash(w)); std::printf("hash %u %zu %016llx\n", (unsigned)fill, trace.size(), (unsigned long long)trace.back());') |
  Set-Content -Encoding ASCII build/head.cpp
@'
include("${CMAKE_CURRENT_LIST_DIR}/trace.cmake")
function(trace_headless)
  get_target_property(src p2e_headless_tests SOURCES)
  list(REMOVE_ITEM src tests/unit/test_headless.cpp)
  set_property(TARGET p2e_headless_tests PROPERTY SOURCES ${src} ${CMAKE_BINARY_DIR}/head.cpp)
  target_include_directories(p2e_headless_tests PRIVATE tests/unit)
endfunction()
if(PROJECT_NAME STREQUAL "mercury_engine")
  cmake_language(DEFER CALL trace_headless)
endif()
'@ | Set-Content -Encoding ASCII build/both.cmake
$tag = 'before'
& $cm -S . -B build "-DCMAKE_PROJECT_INCLUDE=$PWD/build/both.cmake"
& $cm --build build --config Release --parallel 1 --target p2e_headless_tests | Tee-Object build/before-head-build.log
if ($LASTEXITCODE) { throw 'Build failed' }
& build/Release/p2e_headless_tests.exe | Set-Content -Encoding ASCII "build/$tag-head.txt"
if ($LASTEXITCODE) { throw 'Headless failed' }
(Get-Content "build/$tag-head.txt" | Where-Object { $_ -like 'hash *' }).Count
& $ct --test-dir build -C Release --output-on-failure | Tee-Object "build/$tag-ctest.log"
if ($LASTEXITCODE) { throw 'CTest failed' }
```

## Split

Moved the complete draw pass starting at 2D batching to `render.c`, including
text, view selection, mesh culling, sorting and submission. Moved tile tests,
movement, update and respawn to `player2d.c`. The shared inline `player_of`
lookup and two controller declarations live in `internal.h`. Scene lifetime,
bounds, transforms, trigger handling and tick order stay in `world.c`.
No public headers, capacities, cooked structures or test sources changed.
Reversing the moves and private linkage and name changes in memory reproduced
the original `world.c` exactly after line ending normalization.

The host `p2e_runtime` source list in `CMakeLists.txt` includes both files.
The editor links it via `p2e_document` and `p2e_cooker`. Its `stageSources`
call in `editor/app/build.cpp` copies all common C files. Both PS2 manifests
and the diagnostic use the existing `common/src/*.c` glob.

After the split, with the same build directory and MSVC 19.44.35228.0 Release
configuration, compared the complete outputs and removed the instrumentation
from the generated projects before CTest.

```powershell
$tag = 'after'
& $cm --build build --config Release --parallel 1 | Tee-Object "build/$tag-build.log"
if ($LASTEXITCODE) { throw 'Build failed' }
& build/Release/p2e_tests.exe replay | Set-Content -Encoding ASCII "build/$tag.txt"
if ($LASTEXITCODE) { throw 'Replay failed' }
(Get-Content "build/$tag.txt" | Where-Object { $_ -like 'hash *' }).Count
& build/Release/p2e_headless_tests.exe | Set-Content -Encoding ASCII "build/$tag-head.txt"
if ($LASTEXITCODE) { throw 'Headless failed' }
(Get-Content "build/$tag-head.txt" | Where-Object { $_ -like 'hash *' }).Count
foreach ($suffix in '.txt','-head.txt') {
  fc.exe /b "build\before$suffix" "build\after$suffix"
  if ($LASTEXITCODE) { throw 'Trace mismatch' }
}
& $cm -S . -B build -UCMAKE_PROJECT_INCLUDE
if ($LASTEXITCODE) { throw 'Configure failed' }
& $cm --build build --config Release --parallel 1 | Tee-Object build/plain-build.log
if ($LASTEXITCODE) { throw 'Build failed' }
& $ct --test-dir build -C Release --output-on-failure | Tee-Object "build/$tag-ctest.log"
if ($LASTEXITCODE) { throw 'CTest failed' }
```

## Staged PS2 builds

Ran this block on the base with `$tag = 'before'` and again on the split with
`$tag = 'after'`. Used the default script and the full staged manifest.

```powershell
$stage = "build/ps2-$tag"
New-Item -ItemType Directory -Force "$stage/ps2" | Out-Null
Copy-Item -Recurse runtime/common,runtime/scripts "$stage/"
Copy-Item -Recurse runtime/ps2/ee,runtime/ps2/iop "$stage/ps2/"
Copy-Item runtime/ps2/staged.yaml "$stage/ps2.yaml"
Push-Location $stage
try {
  ps2build build --toolchain gcc -o build/gcc 2>&1 | Tee-Object build.log
  if ($LASTEXITCODE) { throw 'PS2 build failed' }
  ps2build validate build/gcc/compile_commands.json
  Get-Item build/gcc/bin/game.elf | Select-Object Name,Length
} finally { Pop-Location }
```

Compared both builds with the size utility supplied by PS2Build.

```powershell
& "$env:LOCALAPPDATA\ps2build\toolchain\ee\bin\mips64r5900el-ps2-elf-size.exe" `
  build/ps2-before/build/gcc/bin/game.elf build/ps2-after/build/gcc/bin/game.elf
Select-String -Pattern 'warning|error' -Path build/*build.log,build/ps2-*/build.log
```

## Worker report

- All 21 host tests passed on each side, including golden, replay and headless.
  The final run used the original tests. MSVC and PS2Build logs had no warnings.
- Both binary comparisons reported no differences. Each of the two fills
  (0 and 0xA5) covered 3,200 platformer steps, 3,225 first-person steps and
  1,008 scripted golden steps. All 14,866 state hashes matched in sequence.
- PS2Build v2026.11.11 validated both staged manifests via `validate_target`.
  GCC linked both games. The compilation databases validated with 40 and 42
  entries respectively. The split build compiled `render.o` and `player2d.o`.

| EE size in bytes | Base | Split | Change |
|---|---:|---:|---:|
| text | 294,620 | 294,916 | +296 |
| data | 268,316 | 268,316 | 0 |
| BSS | 10,394,340 | 10,394,340 | 0 |
| ELF file with debug information | 1,898,728 | 1,910,664 | +11,936 |

The baseline checkpoint is `2225c68`. The split and this report are in the
same commit. Only local outputs in ignored `build/` remain. The editor source
and link paths were inspected with the editor disabled for these host builds.
The coordinator handles the editor build, PCSX2 regression, render comparison
and shared record sync. The 2D gameplay section in `docs/INTERFACE_CONTRACTS.md`
still attributes the whole implementation to `world.c` and needs a coordinator
update. No WSL, emulator or console run here. Hardware validation remains pending.
