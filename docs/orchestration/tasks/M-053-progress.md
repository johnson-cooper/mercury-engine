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

## D-041 candidate, pending after measurements

The baseline reached 11,574 us of accumulated prediction work (42 replay steps on frame 32,061) during the harsh stretch. Keep the collision controller and fixed step used by the server. Batch only local reconciliation after the PS2 receive drain, using the newest accepted snapshot for the current scene. Keep the ordinary interpolation samples and session handling.

Start with 24 replay steps per frame and a 4 ms deadline checked between steps. The deadline leaves 2 ms of the 6 ms target for an in-flight movement step and other prediction work. A movement step is indivisible here, so the deadline alone is not an absolute time bound. Measure the whole prediction window and maximum step cost. If either budget is exhausted, show the new authority in that frame, keep recording and sending input, and resume speculative movement at the first snapshot that fits. This carries zero frames of replay debt. Authority is still as fresh as the most recent snapshot, which depends on the link and the server's 15 Hz publishes.

Considered carrying leftover commands into subsequent frames, which requires staging the world used by collision and could keep a known correction off screen across several snapshots. Combining steps changes jump edges and collision sweeps. A cheaper collision variant introduces another source of client/server differences. The bounded snap uses current authoritative state immediately and trades away local responsiveness while the link keeps producing a backlog over budget.

This is proposed text for the coordinator to revise with the measured limits and results. Next finish the baseline, record its peak and corrections, and stage the unchanged M-054 repeat.

ASan host baseline passed 13/13 network unit tests in 54.88 s. Configured `build-asan` with `-DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF` and the already fetched JSON, stb and cgltf paths. Built in Debug with `--parallel 2`, targeting `p2e_net_tests p2e_session_tests p2e_udp_tests p2e_netconfig_tests p2e_netmatch_tests p2e_srvconfig_tests p2e_serverlog_tests p2e_netarena_tests p2e_netlobby_tests p2e_netrace_tests p2e_netparty_tests p2e_netplay_tests p2e_netgame_tests`. Ran `ctest --test-dir build-asan -C Debug --output-on-failure -R '^(net|session|udp|netconfig|netmatch|srvconfig|serverlog|netarena|netlobby|netrace|netparty|netplay_client_states|netgame)$'` with the MSVC x64 runtime directory on PATH. The linker emitted LNK4300 for incremental linking with ASan. MSVC and CTest output are under `build-asan/m053-baseline-*.log`.

The next soak additionally times the longest individual arena movement step and reports the largest replay step count in each window. These hooks are in the test driver. The next run's log will be `runtime/ps2/build/m053-baseline-repeat/console.log`. Start it on the same runtime base after the active baseline completes.

The repeat also records reconciliation time specifically. The 6 ms target concerns reconciliation, while the separate full-prediction figure includes new input and writing the predicted state. The windows include frames that change connection state.

## First complete unchanged console baseline

`runtime/ps2/build/network-orihf7/soak-arena.json` and `soak-arena.console.log` are the 30-minute capture. All 13 stretches passed. There were 101,400 reported connected frames, 0 late frames, 141 matched console state checkpoints, and 0 mismatches. Work was 1,500/2,940/4,020 us at p50/p95/p99 with a 13,442 us maximum. Prediction peaked at 11,574 us in harsh, then at 8,340 us in blackout-20s and 7,493 us in console-link-cut. The latest periodic samples per attempt sum to 467 corrections over 8,682 comparable reconciliations, including five ordinary snaps. The largest positional correction was 1.131 units. The samples may omit the last partial window of an attempt.

The seven server-gone events occurred during blackout-4s (twice), server-restart, blackout-8s, console-link-cut, blackout-20s and restart-while-bad. All had zero relay datagrams in the preceding three seconds. No unexplained silence was observed in this run.

The second unchanged run uses the same command and the plan above. Output is `runtime/ps2/build/network-hnKNeR`, launch log `runtime/ps2/build/m053-baseline-repeat/console.log`. Wait for its staged builds to complete before editing tracked runtime source, then implement and verify the candidate while this run continues.

## Candidate implementation

The second baseline has staged both original runtime ELFs and begun its clean stretch. The candidate limits the PS2 arena to one local reconciliation per frame, 24 replay steps, and a 4 ms deadline checked between steps. The newest same-scene snapshot is already stored for interpolation. Cases exceeding either replay limit immediately display that snapshot and suppress fresh speculation until a later snapshot can be replayed. The new metrics count fallbacks and transitions in the same life, with displacement at a transition reported separately from aligned corrections.

The arena soak driver asserts the 6 ms reconciliation budget and the runtime step limit on every frame. The Windows baseline and desktop policy are unchanged by the console's opt-in. Next rebuild Release and ASan, run the required host checks, then run the private emulator short cases and repeat the long plan on the candidate.

## Candidate verification in progress

Runtime candidate `3b80e17`. Release `cmake --build build --config Release --parallel 2` and `ctest --test-dir build -C Release --output-on-failure` passed 47/47 (216.82 s). Logs are `build/m053-candidate-build.log` and `build/m053-candidate-ctest.log`. The ASan repeat is running with the same targets and regex as the baseline, in `build-asan/m053-candidate-*.log`.

Upcoming host runs use `node tools/netplay/hostile.mjs --build build --out build/m053-hostile` and `node tools/netplay/soak.mjs --build build --minutes 5 --out build/m053-host-soak`. The private emulator is still occupied by the second baseline. Compile the candidate arena ELF separately in `runtime/ps2/build/m053-candidate-compile` before its emulator slot is free.

## M-054 receive-gap evidence

The second unchanged runtime run reproduced an unplanned server-gone transition in mild. At EE frame 9,778, the successful datagram total was still 2,100, as at frame 9,600. The relay had counted 77 datagrams in the preceding three host seconds. Two datagrams then reached the EE by frame 9,797. A subsequent gap ended after retry and the server began countdown again. The relay counter is an offered-packet observation and cannot establish prior arrival at the adapter's host endpoint.

The emulator log has a 46.966 s wall-time hole between the render and present messages for frame 9,720. Emulated frame pacing reported no late frame. Windows System events record disk 153 retries beginning at 08:06:36.251 UTC and a UASPStor 129 reset at 08:06:50.686 UTC. Drive E is USB disk 2, the disk named by those retry events, and the private PCSX2 was started at about 08:03:45 UTC. This run encountered a host storage stall around 08:06:37 UTC. It is separate evidence from R-074's silences, whose historic run window shows no such disk events. No driver or IOP change is justified by this event.

`logman create trace ... -ets` and `pktmon status` were denied by Windows in this session. Npcap loopback capture worked for five seconds. It counted 69 visible datagrams in the delivered buckets and reported 70 received and zero capture drops. The destination port was owned by the running private PCSX2 process, as checked with `Get-NetUDPEndpoint -OwningProcess`. A longer filtered trace is running for the remainder of `network-hnKNeR`, saved as `host-adapter-udp.jsonl`. The unplanned mild gap preceded the capture. Run the final candidate soak with both the host capture and the EE socket gap counters enabled so any recurrence can be compared directly.

The candidate passed the same 13 ASan network tests (58.71 s) and `ps2build build --toolchain gcc` linked the staged instrumented arena ELF with no warnings in `runtime/ps2/build/m053-candidate-compile/build-candidate.log`. `hostile.mjs` passed all three games. The five-minute host soak is running.

## Remaining emulator verification

The required host tests both passed. `node tools/netplay/hostile.mjs --build build --out build/m053-hostile` passed arena, co-op and racing at 4,000 datagrams/s. `node tools/netplay/soak.mjs --build build --minutes 5 --out build/m053-host-soak` passed all three games and all 13 stretches. Reports are in the named folders. The candidate with both diagnostic wraps also linked via `ps2build build --toolchain gcc` in `runtime/ps2/build/m053-candidate-compile`.

Next, wait for the second baseline and use its full correction and gap figures. Then run the candidate for 30 minutes under the same plan. Launch log `runtime/ps2/build/m053-candidate-soak/console.log`. Use the Release cooker and headless servers from this worktree's `build/Release` and the desktop executable arguments from the integration worktree's `build/editor/Release`. Once the candidate's test writes its staged `NETWORK.CFG`, use `python tests/emulator/network_capture.py <that config> 1860` to collect host arrivals beside its report. After the soak, run all short cases with the soak environment cleared and capture the launch log in `runtime/ps2/build/m053-all-cases/console.log`.

## Completed second baseline and candidate soak started

`network-hnKNeR` passed all 13 stretches with 98,400 reported connected frames, no late frames and no mismatches. Worst reconciliation was 7,812 us (harsh) and worst total prediction was 7,937 us. Across frame windows the maximum replay was 75 steps and the maximum individual movement step took 515 us. The last periodic sample of each attempt sums to 347 corrections over 8,377 comparable reconciliations, with six ordinary snaps and a maximum correction of 2.967 units.

This baseline's two mild server-gone transitions followed the storage stall described above. The seven other transitions coincided with planned outages. The host trace, started after the storage event, ran to 08:33:15 UTC and reported 12,155 captured endpoint arrivals with zero drops. Across both unchanged runs there were 199,800 reported connected frames. The R-074 cause remains open.

Candidate output is `runtime/ps2/build/network-EPRF1t`. Exact launch in PowerShell (output redirected to the previously recorded launch log):

```powershell
$env:P2E_NETWORK_ONLY='arena'
$env:P2E_NETWORK_SOAK='30'
$desktopBuild='E:/orca/workspaces/ps2game-engine/ps2game-engine/build/editor/Release'
node tests/emulator/network.mjs build/Release/p2cook.exe build/Release/netplay_arena_server.exe "$desktopBuild/netplay_arena_desktop.exe" build/Release/netplay_rpg_server.exe "$desktopBuild/netplay_rpg_desktop.exe"
python tests/emulator/network_capture.py runtime/ps2/build/network-EPRF1t/stage/build/bin/NETWORK.CFG 1860
```

Run the Python command independently as soon as the harness has written the config, with output in `network-EPRF1t/host-adapter-udp.jsonl`. Next verify the candidate peak and correction figures, correlate any receive gap with the trace, and run all short PCSX2 network cases.

Through the first four candidate stretches, maxima were 4,140 us for reconciliation, 4,397 us for total prediction and 24 replay steps in a frame. The harsh stretch passed with 11 matching state checkpoints and 0 late frames. The latest correction sample had 22 ordinary corrections, no ordinary snaps, 15 budget fallbacks and 12 switches. Largest switch displacement so far was 1.384 units. Host capture matched the private PCSX2 socket port at startup, confirmed by `Get-NetUDPEndpoint -OwningProcess`. Continue through the blackout and rejoin phases before drawing conclusions about the full run.

The candidate's first two injected blackouts verified the paired receive instrumentation. The EE reported 4,054/4,070 ms between datagrams and 243/244 would-block polls. Complete interior host buckets, after trimming 300 ms from either end for observer timing, contained zero UDP arrivals at the private adapter endpoint. The relay count at both server-gone observations was also zero. These controlled gaps validate the counters. They do not identify the origin of R-074.

## Final verification and disposition

The candidate passed all 13 stretches (`network-EPRF1t`), matching 149 console state
checkpoints, with 101,400 reported connected frames, zero late frames and zero mismatches.
Peak reconciliation was 4,227 us, peak total prediction 4,579 us, maximum movement step
687 us and maximum replay work 24 steps in one frame. The full archived console log contains
zero budget violation markers. Work p50/p95/p99 was 1,500/3,020/4,160 us and peak frame work
was 7,625 us. The harsh stretch peaked at 4,140 us reconciliation, down from 7,812 us in
baseline two. The peak across all stretches fell to 4,227 us. The candidate's latest sample
per attempt yields 84 ordinary corrections over 9,097 comparable reconciliations, one
ordinary snap and 1.003 units maximum ordinary correction. The correction-weighted mean
of the rounded averages was about 0.133 units (baseline one 0.115, baseline two 0.130).
There were 58 budget fallbacks, 44 in-life budget transitions and a maximum transition
displacement of 1.736 units. Samples omit some partial windows.

D-041 proposal for integration: coalesce local arena reconciliation after the PS2 receive
drain. Use the newest same-scene snapshot, at most 24 unchanged controller steps and a 4 ms
deadline before another step. If replay cannot finish within policy, show the current
authority in the same displayed frame (one 16.7 ms frame at 60 Hz) and continue sending
and retaining controls. Speculation resumes on the first replay that fits. The cap adds no
frames of outstanding replay debt, while the freshness of authority still depends on
datagram delivery. The 6 ms ceiling was measured under the soak template and plan. A single
collision step is indivisible and its cost depends on scene content. The alternative
trade-offs are recorded above.

The candidate host capture reported 24,207 datagrams and zero capture drops. All seven
server-gone events followed the planned impairments with zero relayed datagrams in the
previous three seconds. In the 8-second blackout, the scripted retry switched away from
the old port before the relay recovered. The host trace shows the resumed snapshot stream
still reaching the old port while the new ports received one reject each until the seat
could be taken. Those follow-on 4.137 s gaps are explained by the retry interval and seat
reservation. The USB stall in baseline two occurred before host capture started, and the
original R-074 gap remains open. The available evidence supports no IOP or driver change.

All 10 short PCSX2 cases passed in `runtime/ps2/build/network-4it4SB`: coop, coop-turns,
match, loss, four, restart, settings, lobby, adapter and race. The command was the candidate
PowerShell invocation above with both P2E_NETWORK environment variables cleared. The
private instance stopped and restored `EthEnable=false`. Full `suite.ps1` was outside the
requested trigger since runtime edits are limited to `runtime/net` and `runtime/ps2/net`.
The editor was disabled in the local CMake test build. The GUI test client binaries came
from the integration build as described above. Retail hardware, human play and multiple
physical hosts remain unverified.

The orchestration checker still reports that the coordinator's WORKERS records omit the
console and race-export branches and worktrees, and that the branch has code newer than the
shared status pointer `b3fea4f`. Its output is in `build/m053-final-orchestration.log`.
Those records remain with the coordinator. The task branch has no pending edits after the
report commit.
