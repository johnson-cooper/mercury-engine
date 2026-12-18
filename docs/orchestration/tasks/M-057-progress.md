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

## Delivery and installed-editor verification

`cmake --install build --config Release --component p2e --prefix build/m057-install` exited 0. The installed directory contains the editor, cooker, both server tools and both desktop client tools. With that directory prepended to PATH, `p2cook.exe export-server build/m057-editor-arena/project.p2proj build/m057-installed-server` exited 0 and delivered GAME.PAK, netplay_arena_server.exe, README.txt and server.cfg.

Created fresh fixtures with `build/Release/p2cook.exe new build/m057-editor-arena "Mercury Network Playtest" arena` and the same command with `build/m057-editor-rpg` and `rpg`. Added `network` to each fixture's project features. Ran the following installed-editor commands via Start-Process with -PassThru -Wait and redirected output to build/m057-installed-*.log and .err. All four processes exited 0. The scripted success condition checks that the server reports the requested number of seats in play.

```text
build/m057-install/mercury-engine.exe build/m057-editor-arena/project.p2proj --play-clients 2
build/m057-install/mercury-engine.exe build/m057-editor-arena/project.p2proj --play-clients 3
build/m057-install/mercury-engine.exe build/m057-editor-arena/project.p2proj --play-clients 4 --screenshot build/m057-installed-playtest.png
build/m057-install/mercury-engine.exe build/m057-editor-rpg/project.p2proj --play-clients 2
```

The screenshot committed as website/img/network-playtest.png was captured with the build/editor/Release editor and the same four-client invocation, using `--screenshot build/m057-playtest.png`. Visually checked all four seated clients, the playing state and the tick report. The image shows no host address. Ran `python -m pip install --disable-pip-version-check --target build/site-python markdown` and built the website with `python tools/website/build.py` and that local PYTHONPATH. The build emitted 21 pages. The editor-tour page links the image and the generated site's PNG SHA-256 matches the committed source.

Source commits: 019b0d8, c8bcd59, c8b2e55, 368e70c, f9f2769, 21b9b88, de482cb, and the final screenshot and worker report commit. `git diff a091264 --check` passed. No tracked edits are pending. Build outputs and logs remain local under build/ and build-asan-m057/.

Verification scope: the CLI, installed editor playtest, and host tests ran on Windows. The export dialog calls the same export routine tested by the CLI. The file picker was not itself exercised. Host ASan excluded the GUI. Linux, macOS, LAN clients, PCSX2 and retail hardware were not run. No runtime, wire protocol, or staging files were touched. M-056 racing is outside the assigned base and integration had not merged it during this work. Stock host executables include the template behaviours.

Next for the coordinator: review and integrate the candidate, then record the host verification above. This worker's base predates the WORKERS.md registration, which is present in integration commit 61d53be. No shared records were edited by the worker.
