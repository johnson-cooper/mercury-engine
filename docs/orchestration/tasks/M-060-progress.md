# M-060, M-061 and M-062 progress

Base f991d64 on johnson-cooper/mercury-authoring. The worktree started clean with 5,489,766,400 bytes free on E:. Ran node tools/orchestration/check.mjs. This worker leaves shared records with the coordinator.

M-060 starts with the glTF inspection data and the existing cooked Scene view skin path. Release build and test logs will be under build/. M-061 and M-062 have not started.

The starting orchestration check flagged the unregistered worker branch/worktree. CMake on PATH exited 0xC0000139 before configuration. Switched to C:/Program Files/CMake/bin/cmake.exe with build/tmp as TEMP and TMP and borrowed only the integration dependency source directories. The MSVC Release baseline is configuring and will build with --parallel 2. E: still had 5,488,189,440 bytes free.

Viewport integration needs a scope decision. editor/viewport/viewport.cpp owns drawViewport, explicitly disables renderer animation outside Play, and owns the projected overlay and pick handling. Asked the coordinator to add that single file to ownership for the two Scene view features. No feature code is pending.

The coordinator approved editor/viewport/viewport.cpp and its header for preview and picking integration. M-060 source and tests are implemented locally and are being compiled. The first build regenerated while the source list was in flight and failed generation; the explicit second configure succeeded. MSVC Release and host ASan configure logs are in build/ and build-asan/. The baseline and candidate cooker both produced the skinning sample PAK with SHA-256 5EAB4F00E2FEABDC841D16791CF794232600D89A415E85A4686B85CF0E66BF1E. Next are the generated glTF CTest, suite, installed capture and ASan. M-061 and M-062 remain unstarted.

The first Release compile of the generated fixture caught a JSON initializer syntax error and MSVC C4456. Replaced the initializer with assignments and renamed the fixture variable. The final Release build exited 0 with no warnings. Targeted CTest passed core.roundtrip, core.skinning and core.atlas (3/3, 48.50 s). Full Release CTest, an installed editor capture, and the host ASan build are running. Logs are build/m060-{final-release-build,targeted-ctest,release-ctest,install,editor}.log and build-asan/m060-build.log.

## Installed M-060 editor

Installed with `cmake --install build --config Release --component p2e --prefix build/m060-install`. Generated the sample with the integration p2cook and tests/fixtures/skin/generate.mjs (1,008 vertices), added one named material with a base colour, and selected Character. For the final capture, used the installed executable with these arguments:

```text
build/m060-sample/project.p2proj --select Character --screenshot build/m060-scrubbed.png --frames 55 --drag 1002,437,1002,437 --drag 1025,462,1115,462
```

The installed editor exited 0 for the initial selection, playback, and scrub runs. Playback showed an animated wave with Pause at 0.50 s. The scrub capture shows the paused pose at 1.21 s, the source material, the cooked costs, and both unused-clip warnings. Cropped the status bar to keep the project path out of the committed image.

![Installed editor showing the model inspector and paused clip preview](M-060-inspector.png)

## M-060 verification commands

From the worker root, used the native MSVC 19.44.35228 build and CMake/CTest in C:/Program Files/CMake/bin. TEMP and TMP pointed to build/tmp. Configure used the integration tree's dependency sources via FETCHCONTENT_SOURCE_DIR overrides for json, stb, cgltf, sdl, imgui, imguizmo and tinycc (ASan used only json, stb and cgltf).

```powershell
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 @releaseDeps
cmake -S . -B build
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release -R '^core\.(skinning|roundtrip|atlas)$' --output-on-failure
ctest --test-dir build -C Release --output-on-failure --parallel 2
cmake -S . -B build-asan -G 'Visual Studio 17 2022' -A x64 -DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF @asanDeps
cmake --build build-asan --config Release --parallel 2
ctest --test-dir build-asan -C Release -R '^core\.(skinning|roundtrip|atlas)$' --output-on-failure --parallel 2
```

The final Release build passed without warnings and all 52 Release CTests passed in 283.25 s. Targeted Release covered the generated glTF inspector checks and the existing deterministic roundtrip and atlas checks. PAK parity was also verified by cooking the generated sample with the integration and candidate p2cook executables and comparing SHA-256. Source commit 3df4161. ASan CTests used the 14.44.35207 Hostx64/x64 tool directory on PATH. The ASan build emitted the known debug-information warnings C5072 and LNK4302.

M-060 ASan targeted CTest passed 3/3 in 31.53 seconds. No sanitizer errors were reported. The installed editor verification covered the Scene view material and clip information, playback, and pausing through scrubbing. Static clip-use analysis sees authored clips and literal script references. Computed hashes in arbitrary C cannot be resolved by this analysis. No runtime or contract files changed, so PCSX2 and retail tests were outside this verification. E: had 4,895,006,720 bytes free.

M-061 starts now. Use the Scene preview's validated PAK collision and navigation sections for the overlay. Reuse cooker floor and clearance queries for the check and drive the existing path search directly without stepping gameplay. M-061 build and test outputs will be under build/ and build-asan/.

M-061 source and fixture are in place. The first targeted Release CTest passed (1/1, 1.04 s) on the generated clean floor, sealed room, isolated island, entity inside a wall, missing spawn floor, oversized collider and encoder-independent runtime path comparison. The baseline and candidate Arena PAK hashes match at 263B7DCD0789A7635133AB9782E9F43B98D0D168A4B9C6211C2F7F738E27F44C. The complete Release build is in progress. Next are final test and ASan runs and the installed Arena capture. No runtime source changed.

## Installed M-061 editor

Generated Arena with `../ps2game-engine/build/Release/p2cook.exe new build/m061-arena 'Arena collision and navigation' arena`. Cooked it with both cookers to establish the hash above. Reinstalled the Release p2e component into build/m060-install. Ran the installed editor with these arguments:

```text
build/m061-arena/project.p2proj --screenshot build/m061-path.png --frames 78 --drag 449,103,449,103 --drag 561,132,561,132 --drag 539,465,539,465 --drag 717,454,717,454
```

The overlay, path and Check level screenshot runs exited 0. The probe drew two runtime waypoints in yellow. Check level showed 156 static triangles and a 42 x 42 navigation grid against the 128 x 128 limit. The committed capture excludes the status bar with the project path.

![Installed editor showing the cooked Arena collision, navigation grid and a probe path](M-061-overlay.png)

## M-061 verification commands

```powershell
cmake -S . -B build
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release -R '^level_inspection$' --output-on-failure
ctest --test-dir build -C Release --output-on-failure --parallel 2
cmake -S . -B build-asan
cmake --build build-asan --config Release --parallel 2 --target p2e_level_inspection_tests
ctest --test-dir build-asan -C Release -R '^level_inspection$' --output-on-failure
```

The final MSVC Release build had no warnings. All 53 Release CTests passed in 194.46 s, including the existing deterministic roundtrip. The targeted host ASan test passed in 2.51 s with no sanitizer finding. Its build emitted the existing ASan debug-information warnings. Release logs are build/m061-{configure,final-release-build,release-ctest}.log and ASan logs are build-asan/m061-{configure,build,ctest}.log. The collision and navigation source commit is 00dac70. Wall checks test entity origins against closed static geometry and moving boxes, and tile checks use cooked solid flags. They do not infer volumes from arbitrary open mesh surfaces. The floor-region check reports sampled floor outside the navigation flood. Runtime, PAK format and contracts did not change. No PCSX2 or retail validation ran.

M-062 starts now with the same export profile and runtime codec. Free space on E: was 4,874,797,056 bytes. Build and test logs will be in build/ and build-asan/.

M-062 configure initially rejected linking the runtime network target into the offline editor. Kept the guard intact and changed the inspector to generate metadata from the shared headers and codec table constants. The tests link the real encoder independently. The new configure succeeded, and Release compilation is running. The inspector uses the exported project profile, cooked entity counts, the fixed snapshot rate and the same bounded process stats pipe as the playtest panel. The Arena and Racing projects are prepared under build/. No host network settings changed.

## Installed M-062 editor

Generated Racing with `build/Release/p2cook.exe new build/m062-racing 'Racing replication' racing` and enabled the network feature in that fixture and the Arena fixture. Reinstalled the p2e component into build/m060-install. The installed executable exited 0 for Arena, Racing, and the offline skinning sample with `--show replication --screenshot <capture>`. The offline panel said "This project has no network game." Arena showed four configured seats and the 1,198-byte worst-case snapshot. Racing showed 94 to 238 bytes across one through four human seats.

The installed editor also exited 0 for `build/m062-racing/project.p2proj --show replication --play-clients 2 --screenshot build/m062-racing-live.png`. The panel showed the loopback server's bounded stats line with two seated players in playing state, tick times, and cumulative byte counters. The committed captures exclude the status bar and contain no host address or project path.

![Installed Arena replication inspector](M-062-Arena.png)

![Installed Racing replication inspector with live statistics](M-062-Racing.png)

## M-062 verification commands and handoff

```powershell
cmake -S . -B build
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release -R '^(replication_inspection|playtest_process|network_profile)$' --output-on-failure --parallel 2
ctest --test-dir build -C Release --output-on-failure --parallel 2
cmake -S . -B build-asan
cmake --build build-asan --config Release --parallel 2 --target p2e_replication_inspection_tests p2e_playtest_process_tests
ctest --test-dir build-asan -C Release -R '^(replication_inspection|playtest_process)$' --output-on-failure
cmake --install build --config Release --component p2e --prefix build/m060-install
python tools/website/build.py build/m062-site
git diff f991d64 --check
node tools/orchestration/check.mjs
```

MSVC Release had zero warnings. Targeted Release CTest passed 3/3 in 9.69 s and final Release CTest passed 54/54 in 219.85 s. Targeted ASan passed 2/2 in 1.24 s with no sanitizer findings. ASan used the same compiler PATH and debug-information warning scope as M-060. Logs are build/m062-{final-configure,release-build,targeted-ctest,release-ctest,install,site}.log and build-asan/m062-{configure,build,ctest}.log. The website built 21 pages with the Markdown module from the previous worker's local dependency folder on PYTHONPATH. No installed racing playtest processes remained. Free space on E: was 4,851,953,664 bytes.

Feature commits are 3df4161 (M-060), 00dac70 (M-061), and 6a2a8be (M-062). The final orchestration check reported that the worker checkout's WORKERS.md lacks this branch and worktree and that STATUS.md predates the three source commits. Its output is build/m062-orchestration.log. The dispatch assigns shared records to the coordinator, so this worker made no shared-record edits. Next are independent review and integration, followed by the coordinator's record update.

Replication estimates cover snapshot UDP payload output at the shared protocol rate. Arena and co-op estimates budget for changed entries up to the wire caps. Racing uses human seats and the export's default of zero computer cars. The live verification was a two-client localhost run. No runtime, wire, PAK format or contract files changed. ASan covered the targeted host tests with the GUI disabled. Linux, macOS, remote network clients, PCSX2 and retail hardware were outside this verification.
