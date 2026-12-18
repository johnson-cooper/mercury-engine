# M-057 progress

Base a091264. Worktree started clean with 11.8 GB free on E:. The orchestration check ran in the worker worktree. M-056 is outside this base. C24 fixes co-op at two seats; arena supports two through four.

The isolated MSVC Release baseline is building in build/ using dependency sources from the integration build. Commands and results will be recorded below. Next is shared export and host-only co-op config support, then the editor process owner and tests. There are no uncommitted source edits.

Implemented dedicated-server export, co-op config loading, and the editor's network playtest panel and process owner. Added export and process CTests plus scripted editor playtest support. The current build's logs are m057-configure.log and m057-baseline.log in this worktree and build/m057-asan-*.log. The first Release build regenerated after source edits, so it will not be reported as a pristine baseline. Next: build the current revision, run CTest and the scripted editor, and capture the panel for the website. No PS2 files, staging files, shared records or contracts were edited.

Follow-up before verification: normalize an existing destination selected with a trailing separator, reject invalid scripted client counts, and match the cooker executable via its path or PATH entry. The worker's initial orchestration check exited 1 because WORKERS.md lacks the newly dispatched branch and worktree. Shared records belong to the coordinator.

Source inspection caught a profile detection error before the first test run. Secondary bodies inherit the primary player's movement settings and lack their own Player or FpsPlayer component. The selector now uses the reserved guest IDs and checks the authored primary and body shape.

Targeted MSVC AddressSanitizer playtest_process passed (1/1) with the ASan runtime on PATH. The site built 21 pages using the local build/site-python dependency folder. dumpbin /dependents on the Release server confirmed its VCRUNTIME140.dll dependency. The generated hosting README now names the Visual C++ Redistributable prerequisite for MSVC packages. Full tests and the editor capture are next.

The first desktop build reported C4458 for the local host-tool path hiding Editor::tools. Renamed the local and added the playtest startup error to the editor log for scripted diagnostics. The final build will recompile this translation unit.

## Host verification

MSVC 19.44.35228, Visual Studio 17 2022, x64. Used the native cmake.exe and ctest.exe in C:/Program Files/CMake/bin. The first configure borrowed only dependency source folders from ../ps2game-engine/build/_deps. All generated outputs are private to this worktree.

```powershell
$dep = (Resolve-Path ../ps2game-engine/build/_deps).Path
$releaseDeps = @('json','stb','cgltf','sdl','imgui','imguizmo','tinycc') | ForEach-Object { "-DFETCHCONTENT_SOURCE_DIR_$($_.ToUpper())=$dep/$_-src" }
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 @releaseDeps
cmake --build build --config Release --parallel 5
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure --parallel 3
$asanDeps = @('json','stb','cgltf') | ForEach-Object { "-DFETCHCONTENT_SOURCE_DIR_$($_.ToUpper())=$dep/$_-src" }
cmake -S . -B build-asan-m057 -G 'Visual Studio 17 2022' -A x64 -DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF @asanDeps
cmake --build build-asan-m057 --config Release --parallel 3
cmake --build build-asan-m057 --config Release --parallel 4
ctest --test-dir build-asan-m057 -C Release -R '^playtest_process$' --output-on-failure
ctest --test-dir build-asan-m057 -C Release --output-on-failure --parallel 3
```

Added the MSVC 14.44.35207 bin/Hostx64/x64 directory to PATH for the sanitizer CTests. The final Release build had zero warnings and CTest passed 49/49 in 115.74 s. Server export passed in 62.97 s and playtest_process in 1.63 s. Host ASan CTest passed 46/46 in 164.08 s. Server export passed in 77.12 s. The ASan Release compiler and linker issued C5072 and LNK4302 about missing debug info. Logs are build/m057-{release,asan}-{final-build,ctest}.log. The first non-ASan build logs were moved to build/m057-configure.log and build/m057-first-build.log.

Next: finish the p2e install and the scripted editor runs, then record the screenshot and integrate it into the editor-tour page. No tracked source changes are pending.
