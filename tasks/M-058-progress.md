# M-058 collision portability

Started from `9344387` with a clean worktree. Read C4, the collision fixtures and the worker brief. `E:` had 10.73 GiB free at startup.

`gh run view 50207116114 --log-failed` confirms the same turned-wall assertion failed on Ubuntu Release, Ubuntu sanitizers, and macOS Release. The assertion does not print the angle or which condition failed. Ubuntu WSL has GCC/G++ 15.2, CMake and Make. Started MSVC Release in `build/` and a WSL Release collision build in `build-linux/release/`, with logs beside each build and the existing pinned dependency sources supplied via CMake's `FETCHCONTENT_SOURCE_DIR_*` options.

The `/mnt/e` configure took over three minutes before generation, so I cancelled that configure and mirrored the source into WSL's native filesystem with `git archive` and `tar`. The mirror path is in `build-linux/mirror-path`. The reproducible build command from Windows is `wsl -d Ubuntu -- bash build-linux/native-baseline.sh`. GCC 15.2 Release configured with `P2E_BUILD_EDITOR=OFF` and `ctest --test-dir build-linux/release --output-on-failure -V -R '^core\.collision$'` passed the original 17°, 30°, and 61° cases. Read-only `gh run view 50207116114 --log` shows CI also used GCC 15.2 on Ubuntu and AppleClang 17 on macOS. The exact CI angle is unverified.

`wsl -d Ubuntu -- bash build-linux/perturb.sh` varied seven angles by a few float ULPs and reproduced 11 failures in WSL. At 29.9999962° and exactly 45° the second second of movement advanced zero metres, with `grounded=1` and `feet=0`. Added 45° to the committed regression loop with the original assertion. Logs are `build-linux/native-baseline.log` and `build-linux/perturb.log`.

`wsl -d Ubuntu -- bash build-linux/trace.sh` captured three consecutive fraction-zero contacts at 45° after reaching x=0.188909054. The first projects an inward horizontal dot of -0.0471404493. The next two report -1.86264515e-9 against the same wall normal (0.707106829, 0, 0.707106709). Projection cannot change the stored delta at that magnitude, and the pass cap discards the slide every update. The near-30° trace shows the same mechanism with a residual of -9.31322575e-10. This explains the sensitivity to rounding. Which specific float computation shifted on CI remains unverified.

FPS wall projection now biases the horizontal component outward by a bound proportional to the float roundoff of its dot product. Each recast still sweeps the full remaining movement with the original radius and the three-pass limit. On the shared PS2 code path this changes the last bits of wall slides and prevents a contact from being repeated if the local projected dot would have rounded inward. The general query and vehicle code are unchanged.

`wsl -d Ubuntu -- bash build-linux/regression.sh` rebuilt the committed regression against the old FPS source and got the one expected assertion failure (`regression-red.log`). The same command copied the fix in, rebuilt, and passed the test (`regression-green.log`). `wsl -d Ubuntu -- bash build-linux/perturb-green.sh` passed all 175 angle variants. Restored the production test from the worktree in the WSL mirror for the full suite.

Both host Release builds and MSVC ASan are in progress. Windows logs are `build/{configure,cook-build,build,core-ctest,full-ctest}.log` and `build-asan/{configure,build,ctest}.log`. WSL's editor-enabled build and suite use `wsl -d Ubuntu -- bash build-linux/full.sh` with `build-linux/full-*.log` for output. For the optional desktop netplay test, WSL uses the checksum-verified portable Node v24.22.3 executable in `build-linux/node/bin/`. No package or system configuration changes were made.

Private PCSX2 instance setup allocated DebugServer 21547 and PINE 28047. The three checks run sequentially after the candidate `build/Release/p2cook.exe` is available. Platformer staging and the five heartbeat commands are in `build/m058-platformer.ps1`. Their logs and the arena/racing summaries are under `runtime/ps2/build/m058-targeted/`. The full emulator suite is outside task scope.

The initial `node tools/orchestration/check.mjs` flagged that this branch and worktree were absent from `WORKERS.md`. That record belongs to the coordinator.

The WSL editor build initially failed because the Windows-sourced TinyCC scripts had CRLF line endings and the minimal dependency archive lacked `stb_image_write.h`. I normalized shell and make scripts in the private WSL dependency copy and copied the missing header from the pinned STB checkout. `wsl -d Ubuntu -- bash build-linux/full-lf.sh` then built the full Release tree. The suite passed 47/48, including every collision check. The `netplay_desktop` case connected both clients and reached Playing before its 45-second CTest timeout. Retrying the full suite with `LP_NUM_THREADS=2` to limit Mesa's software-rendering threads.

Windows ASan built the collision executable, with compiler/linker diagnostics about missing debug symbols. Its first run ran out of ASan allocator memory, and the retry uses `ASAN_OPTIONS=quarantine_size_mb=16:thread_local_quarantine_size_kb=128:malloc_context_size=12`. The parallel MSVC Release build also hit a compiler heap error building SDL, so the next build attempt will run serially. The candidate cooker built without warnings.

The first platformer boot exceeded the private listener startup time and logged D3D12 `8007000E` when creating a command queue. The same PS2Build artifacts passed the boot and heartbeat checks on retry after racing finished.

## Verification results

- Windows MSVC 19.44, editor-enabled Release. `cmake -S . -B build -DP2E_BUILD_EDITOR=ON` with the pinned local JSON, STB, cgltf, SDL, ImGui, ImGuizmo and TinyCC FetchContent sources. `cmake --build build --config Release --target p2cook --parallel 1` and `cmake --build build --config Release --parallel 1` completed without warnings. The interrupted initial parallel build left `tcc.exe` without `libtcc1.a`, which the compiler test detected. Moved that generated executable aside and rebuilt it with `cmake --build build --config Release --target mercury_tinycc --parallel 1`. The rebuilt compiler and archive passed the fixture. Logs `build/cook-build.log`, `build/build-serial.log` and `build/tinycc-rebuild.log`.
- Windows Release CTest passed **47/47** across two selections. `ctest --test-dir build -C Release --output-on-failure -R '^core\.'` passed **30/30** (collision in 87.07 s), and `ctest --test-dir build -C Release --output-on-failure -E '^core\.'` passed **17/17** after the TinyCC rebuild. Logs `build/core-ctest.log` and `build/noncore-ctest-final.log`. The two selections cover all registered tests without repeating the ten-minute core run.
- Ubuntu 26.04 WSL, GCC 15.2, full editor-enabled Release. `LP_NUM_THREADS=2 ctest --test-dir build-linux/release -C Release --output-on-failure` from the native mirror passed **48/48** in 25.29 s, including `netplay_desktop` in 6.23 s. Log `build-linux/full-ctest-retry.log`.
- Windows MSVC 19.44 ASan. `cmake -S . -B build-asan -DP2E_BUILD_EDITOR=OFF -DP2E_ASAN=ON` with local pinned FetchContent inputs, then `cmake --build build-asan --config Release --target p2e_tests --parallel 1`. `ctest --test-dir build-asan -C Release --output-on-failure -R '^core\.collision$'` with the reduced quarantine above passed **1/1** in 220.37 s. Log `build-asan/ctest-low-memory.log`.
- `node tests/emulator/platformer.mjs <absolute build/Release/p2cook.exe> <fresh runtime/ps2/build/m058-targeted/platformer> <its PS2Build game.elf>` built the replay, dense and transform fixtures. `node build/m058-platformer-heartbeats.cjs` proved `--platformer`, `--roundtrip`, `--restart`, `--dense` and `--transforms` on those same artifacts using private `launch --elf`, `heartbeat.mjs`, and `stop`. All five passed with zero dropped ticks at the measured heartbeats. Outputs `runtime/ps2/build/m058-targeted/platformer-retry.log` and `runtime/ps2/build/replay-7b9aIa/`.
- `node tests/emulator/arena.mjs build/Release/p2cook.exe` passed, with the expected match result and `dropped_ticks=0`. Outputs `runtime/ps2/build/m058-targeted/arena.log` and `build/arena-emu-dQwNui/`.
- `node tests/emulator/racing.mjs build/Release/p2cook.exe` passed both boots, with all four cars in the expected order, lap and finish deltas within one tick, and the best lap persisted and restored at 1,325 ticks. Outputs `runtime/ps2/build/m058-targeted/racing.log` and `build/racing-emu-XVdhWN/`.

The private instance is stopped and both listener lists are empty. No retail PS2, macOS, or post-fix GitHub release job was run. Windows registers 47 tests in this checkout. The read-only tagged CI log confirms Windows also ran 47 on tag `v0.2.0`. The Linux-only `netplay_desktop` check gives WSL 48. The coordinator has since registered the branch and worktree in `WORKERS.md` on `mercury/integration`.

## Commits

- `b2480c0` baseline and build setup.
- `5c553f5` adds the 45° regression.
- `37cb74e` fixes the FPS wall projection.
- `b2ecc26`, `aaba0f9`, `2817d83` record verification and retries.
- The tip after those commits contains this final Windows verification report. `git diff 9344387 --check` passed, and `E:` finished with 8.01 GiB free.

Candidate is ready for coordinator review. The original CI failure angle remains unconfirmed. The reproducible 29.9999962° and 45° stalls show the same zero-fraction repeated wall contact, and the fix passed the local regression and perturbation runs.
