# M-053 and M-054 worker progress

Base `b66d7c8`, branch `johnson-cooper/mercury-consolenet`. Startup orchestration check reported that the coordinator's records do not yet list this worktree and the racing export worktree. Shared records are coordinator-owned.

## Before the first run

Run the unmodified PS2 arena for 30 minutes with M-052 in place. The launch log is `runtime/ps2/build/m053-baseline-1/console.log`. The harness prints its generated `runtime/ps2/build/network-*` output folder on the first line. Use that run for the M-053 baseline and the first M-054 repro attempt. Next collect the per-stretch prediction maxima, correction counters and receive history, then repeat the unchanged run if there is no unexplained receive gap.

The host cooker and servers are from the integration worktree's Release build. Use its editor Release directory for the desktop executable arguments, which the soak harness checks for existence. The soak runs headless clients.

## First launch and diagnostic retry

The first attempt staged `runtime/ps2/build/network-9jDUE2`. PS2Build built both ELFs. The private instance connected at frame 656 and received its first snapshot at frame 657, but the runner observed the joined console already playing and kept waiting for the earlier transient state. Retry with a test-only fix to accept either joined state and with periodic prediction and correction samples. The retry uses engine code from the same base. Its launch log is `runtime/ps2/build/m053-baseline-2/console.log`.

The prediction samples cover connected frame windows, with the peak frame number, time and replay steps on that frame. Correction figures are cumulative for each session attempt and reset at a new session. The server-gone records carry the EE's datagram totals and the relay's last-three-seconds count. That relay count is not an adapter ingress measurement.

Next run the corrected harness and measure before changing prediction.

The first invocation exited 1 with `actual: playing`, `expected: waiting`. The private instance shut down and the original INI was restored. The retry is staged in `runtime/ps2/build/network-orihf7`. Both attempts used these commands in PowerShell, with standard output and errors captured in the launch logs above.

```powershell
$env:P2E_NETWORK_ONLY = 'arena'
$env:P2E_NETWORK_SOAK = '30'
$hostBuild = 'E:/orca/workspaces/ps2game-engine/ps2game-engine/build'
node tests/emulator/network.mjs "$hostBuild/Release/p2cook.exe" "$hostBuild/Release/netplay_arena_server.exe" "$hostBuild/editor/Release/netplay_arena_desktop.exe" "$hostBuild/Release/netplay_rpg_server.exe" "$hostBuild/editor/Release/netplay_rpg_desktop.exe"
```

## Host baseline

`C:/Program Files/CMake/bin/cmake.exe -S . -B build -G "Visual Studio 17 2022" -A x64 -DP2E_BUILD_EDITOR=OFF`, then `cmake --build build --config Release --parallel 2` completed without compiler warnings in `build/m053-baseline-build.log`. `ctest --test-dir build -C Release --output-on-failure` passed 47/47, 85.74 s, with output in `build/m053-baseline-ctest.log`.

The first complete sample windows had peaks of 4,008 us (28 replayed steps) in clean, 4,791 us (20) in mild, and 5,998 us (39) in leave-and-rejoin. At the end of the mild sample, attempt 1 had 65 corrections, 3 snaps, 0.133 mean and 1.131 maximum correction units. The run is continuing through the remaining impairment stretches. Next collect its full report and stage a second unchanged run.
