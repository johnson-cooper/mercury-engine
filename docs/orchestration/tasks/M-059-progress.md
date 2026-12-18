# M-059 progress

Started from clean b66d7c8 on johnson-cooper/mercury-raceexport. E: had 6.84 GB free. Ran node tools/orchestration/check.mjs. It reported both current dispatch branches and worktrees missing in WORKERS.md, which the coordinator owns.

Implemented racing profile detection for a networked startup track and the template's reachable online track, racing config export, host tool installation and editor launch, and flushing listen/stats output for redirected pipes. Added profile and export CTests and updated the hosting tutorial. Release configuration is in progress. Next are Release build, CTest, installed editor runs and host ASan. Logs will be under build/ and build-asan/.

Configured both isolated MSVC x64 build trees using the integration tree's dependency sources. Release compilation is running with --parallel 2. E: had 6.54 GB free at the last check. Build logs are build/m059-release-build.log and build-asan/m059-configure.log.

The initial Release compilation completed without warnings. Its CMake configure had read the old target list before the source commit, so the first install omitted the racing tools. The incomplete test log and failed install log are saved as build/m059-stale-*.log. Stopped that CTest process and started an explicit configure and incremental rebuild. Both racing CTest entries are present in the ASan configuration.

The regenerated Release build exited 0 without warnings. Targeted CTest network_profile passed (1/1, 9.58 s). The p2e install now includes both racing executables, and the installed p2cook export produced exactly GAME.PAK, netplay_racing_server.exe, README.txt and server.cfg. The installed editor exited 0 for each scripted count (2, 3, 4). The 4-client screenshot shows all seats in playing state at tick 361 and no address. The website built 21 pages and the linked image matched the source hash. Full Release CTest is running. Host ASan follows it.

## Host verification commands

Windows x64, MSVC 19.44.35228 and the native CMake/CTest under C:/Program Files/CMake/bin. Configure used read-only dependency sources from the integration tree and wrote all outputs locally.

```powershell
$dep = "E:/orca/workspaces/ps2game-engine/ps2game-engine/build/_deps"
$releaseDeps = @("json","stb","cgltf","sdl","imgui","imguizmo","tinycc") | ForEach-Object { "-DFETCHCONTENT_SOURCE_DIR_$($_.ToUpper())=$dep/$_-src" }
$asanDeps = @("json","stb","cgltf") | ForEach-Object { "-DFETCHCONTENT_SOURCE_DIR_$($_.ToUpper())=$dep/$_-src" }
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 @releaseDeps
cmake -S . -B build
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release -R "^network_profile$" --output-on-failure
ctest --test-dir build -C Release --output-on-failure
cmake -S . -B build-asan -G "Visual Studio 17 2022" -A x64 -DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF @asanDeps
cmake --build build-asan --config Release --parallel 2
ctest --test-dir build-asan -C Release --output-on-failure --parallel 2
```

The full Release run passed 52/52 in 288.96 s. The server export tests took 11.06 s (arena and RPG) and 9.29 s (racing). The network_profile test took 8.12 s and playtest_process took 0.10 s. Logs are build/m059-{configure,reconfigure,final-release-build,release-ctest}.log.

Host ASan passed 49/49 in 228.35 s with the MSVC 14.44.35207 bin/Hostx64/x64 directory on the CTest PATH. The racing export passed in 19.88 s and the profile test passed in 10.35 s. The ASan build emitted only C5072 and LNK4302 about missing debug information. Instrumented tests reported no sanitizer errors. Logs are build-asan/m059-{configure,asan-build,asan-ctest}.log.

## Installed editor and website commands

Installed the p2e component and prepended its directory to PATH. Appended "network" to the new project's features array. The editor runs used Start-Process -Wait -PassThru -WindowStyle Hidden with redirected output.

```text
cmake --install build --config Release --component p2e --prefix build/m059-install
p2cook.exe new build/m059-verified-racing "Sunspur Circuit" racing
p2cook.exe export-server build/m059-verified-racing/project.p2proj build/m059-installed-server
build/m059-install/mercury-engine.exe build/m059-verified-racing/project.p2proj --play-clients 2
build/m059-install/mercury-engine.exe build/m059-verified-racing/project.p2proj --play-clients 3
build/m059-install/mercury-engine.exe build/m059-verified-racing/project.p2proj --play-clients 4 --screenshot build/m059-racing-playtest.png
python tools/website/build.py build/m059-site
```

All of those commands exited 0. The scripted editor succeeds when the server reports the requested number of seated players in the playing state. No installed playtest processes remained after exit. Logs are build/m059-installed.log and build/m059-installed-{2,3,4}.{log,err}. The website command used the existing ../mercury-serverexport/build/site-python Markdown dependency through PYTHONPATH.

## Handoff

Implementation is in 5e6157a, with a comment correction in 91c4458 and the website capture in 0888621. `git diff b66d7c8 --check` passed. Free space on E: was 5.52 GB after testing. The final orchestration check exited 1 on the worker branch because the checked-out shared records predate these dispatch registrations and code commits. Details are in build/m059-orchestration.log. The shared records belong to the coordinator.

Review and integration are next. Verification covered Windows x64, loopback sessions with scripted clients, and the export routine shared by the editor and CLI. The editor's native export picker, a race played by people, other operating systems, remote LAN clients, PCSX2 and retail hardware remain unverified. Host ASan covered the host tools and core with the GUI disabled.
