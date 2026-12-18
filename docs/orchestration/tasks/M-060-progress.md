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
