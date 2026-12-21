# Test results

Dated runs from the general-purpose phase. All on Windows 11: MSVC Release for the desktop,
PS2Build GCC for the PS2, private PCSX2 instance, software GS, retail memory, NTSC. **Emulator
results are not hardware results.** Console results go in
[HARDWARE_TEST_RESULTS.md](../../HARDWARE_TEST_RESULTS.md) (none yet), benchmark figures in
[BENCHMARK_RESULTS.md](../../BENCHMARK_RESULTS.md) (PCSX2 only). Newest last.

### R-001 Baseline, 2026-12-14, code of `ef0d3f1`
Desktop build without warnings; `ctest` 4/4; benchmark-checker tests 9/9; four PS2Build variants
without warnings; 30 emulator checks passed.

### R-002 M-002 merged, 2026-12-14, `e9d46ac`
Combined suite: four PS2 builds without warnings, 32 emulator checks passed, including the
diagnostic program and the DMA fault tests. The worker reported 11 PCSX2 benchmarks passing their
gates on its own branch; the coordinator did not rerun them on the merged tree.

### R-003 M-003 merged, 2026-12-14, `5724ff7`
`ctest` 21/21, no warnings. Worker-reported and not rerun: GCC 15.2 with AddressSanitizer and
UBSan under WSL passed (`tasks/M-003-report.md`).

### R-004 M-004, 2026-12-14, `5622af2`
`ctest` 21/21, no warnings. A format 3 platformer project exported from the editor through
PS2Build. The Project features window checked by screenshot. The emulator suite was not rerun
(cooked data unchanged).

### R-005 M-005 combined suite, 2026-12-14, runtime of `8a7f3a1`
Run by the Codex worker on its branch before the merge, with the same runtime sources; logs read by
Claude. Every step passed, including ten feature builds. The one `FAIL` line in `diag.log` is the
case that feeds the diagnostic damaged data and expects failure. Logs (untracked, UTF-16, on this machine only; preserved from `codex-ps2-runtime` on 2026-12-19):
`E:/orca/workspaces/ps2game-engine/ps2game-engine/runtime/ps2/build/m005suite/logs`.

### R-006 M-005 editor side, 2026-12-14, `be73a37`
`ctest` 21/21, no warnings; `features.mjs` passed; `boot.mjs` 6/6 cases; a platformer exported
from the editor built without warnings and reached frame 120 with 3D off, and again with saves and
MMCE also off (no card or MMCE modules generated). Turning audio off on that project was refused,
naming the coin that uses a sound. **Not rerun:** the rest of the combined suite, although
`boot.mjs`, `features.mjs` and `suite.ps1` changed.

### R-007 Default build before and after M-005, 2026-12-14
`runtime/` of `703ad27` and of `db858ac` (same code as `be73a37`), each with the unchanged
`staged.yaml` and default scripts, built with `ps2build build --toolchain gcc`, no warnings,
measured with the toolchain's `size`.

| | Before | After |
|---|---:|---:|
| ELF file | 1,896,248 | 1,893,900 |
| text | 294,024 | 293,712 |
| data | 268,316 | 268,316 |
| bss | 10,394,340 | 10,394,340 |

Not byte-identical: 312 bytes less code, the same data and BSS.

### R-008 Records and packaging, 2026-12-14, `d167e12`
Desktop build without warnings, `ctest` 21/21, and `cmake --install` of the editor component
leaves `docs/orchestration/` and the moved roadmap out of the package.

### R-009 Orchestration check, 2026-12-14, `0cd864d`
`check.mjs` passes on the committed records. With errors planted and then removed, it reported a
task done without a test record, a missing commit, a done task with an unfinished dependency,
records older than the code and an unlisted branch. An earlier version skipped two-digit task IDs.

### R-010 M-015 wire contract, 2026-12-15

Checked header offsets and size with Python `struct.Struct('<4sBBBBIIIIHH')`. The independent
encoding of the documented HELLO matches the 44 bytes in docs/NETWORK_PROTOCOL.md, and the
1172-byte body limit plus 28-byte header is exactly 1200. Reviewed the state, bounds and reserved
field tables for consistency. `git diff --check` passed. M-006 implements and tests the codec.

### R-011 Resumed desktop baseline, 2026-12-15, code of `4511aa2`

MSVC Release configured and built with CMake using `--parallel 2`, with no compiler warnings
in the build log. `ctest --test-dir build -C Release --output-on-failure` passed 21/21 in
47.95 seconds. Logs are in `build/resume-baseline/`. The combined emulator suite is still running.

### R-012 M-006 worker checks, 2026-12-15, candidate `07b6304`

Worker report `docs/orchestration/tasks/M-006-progress.md` on the task branch records MSVC x64
RelWithDebInfo with AddressSanitizer, focused CTest 1/1, and a warning-free strict GCC 15.3.0
run. Seeded fuzz inputs: 100,000, with 15,752 canonical accepts and 84,248 rejects. The two
eight-slot queues total 19,236 host bytes in caller-owned memory. The offline PS2Build source
lists omit the module. Integration baseline and independent review are pending.

### R-013 M-013 PS2Build compile, 2026-12-15, `b22cce7`

From `runtime/ps2`: `ps2build build -c netprobe.yaml -o build/m013-compile --toolchain gcc`.
GCC built both the standalone Ethernet ELF and a matched control. An installed SDK comment
triggered GCC's `-Wcomment`. The diagnostic now scopes that suppression to `ps2ip.h` and the
rerun had no warnings. SDK binutils confirmed the object references `lwip_*` socket symbols
directly. The load segment grew from `0x32844` to `0x8ca84` (369,216 bytes). The `size`
text/data/BSS values changed from 163,832 / 7,484 / 35,268 to 270,960 / 46,640 / 258,180 bytes.
This is a link comparison only. The same command at `fad08a3` passed without warnings after
adding the heap measurements. Both ELF load segments increased by 128 bytes, leaving the same
369,216-byte delta. IOP and dynamic EE costs require live tests.

### R-014 M-007 worker checks, 2026-12-15, candidate `1a1deff`

Worker built the MSVC Release cooker, core and headless tests with CMake `--parallel 1`
without warnings. CTest passed 18/18 plus 2/2 focused reruns. The retained PAK 5 and
new PAK 6 fixture both measure 69,632 bytes total and 34,816 resident. Yard and Hall scene
blobs grew by 154 and 196 bytes respectively. The independent Python fixture check
recomputed content hash `aefe3635c2aae441`. Exact commands and logs are in the task branch
report `docs/orchestration/tasks/M-007-progress.md`. Editor, PS2Build, PCSX2 and independent
review remain pending.

### R-015 M-016 review of M-006, 2026-12-15, `07b6304`

Independent Codex review reviewed framing, length checks, ownership, sequence arithmetic,
queue bounds and offline link exclusion. Strict GCC, MSVC ASan and supplementary wire tests
passed. Two directed test gaps were found, for nonzero acknowledgment serialization and
inconsistent WELCOME frequencies when both values are individually in range.
See [the review](tasks/M-016-progress.md) for the exact commands and findings.

### R-016 Review-driven codec tests, 2026-12-15, `16561e9`

The M-006 worker added independent bytes for a nonzero acknowledgment and history, kept the
ACK-of-zero exchange, and verified encode/decode rejection of inconsistent WELCOME frequencies.
Focused MSVC AddressSanitizer CTest passed 1/1 with no findings. The candidate merged as
`bd2a9ad`. See the [worker report](tasks/M-006-progress.md) for commands.

### R-017 M-006 integration, 2026-12-15, `bd2a9ad`

`cmake -S . -B build`, `cmake --build build --config Release --target p2e_net_tests --parallel 1`
and `ctest --test-dir build -C Release --output-on-failure` passed on Windows MSVC, 22/22
in 61.10 seconds. Logs are in `build/m006-integration/`. SDK `nm` found no `p2e_net_`,
`p2e_udp_` or `lwip_` symbols in the default PS2 ELF from the running baseline. Its
staged runtime sources are identical to those at the M-006 merge.

### R-018 M-017 review of M-007, 2026-12-15, candidate `1a1deff`

Independent Codex review passed the headless fixture, version-1 save bridge and a host-stubbed
PS2 loader smoke. It found prebuilt ELF compatibility validation missing from CLI export,
understated module masks accepted, and format notes to refresh. See
[the review](tasks/M-017-progress.md) for checks and reproduction. Addressing the findings is
part of M-007.

### R-019 M-018 host UDP checks, 2026-12-15, `fc51e0e`

The MSVC Release target `p2e_udp_tests` built without warnings, and
`ctest --test-dir build -C Release -R '^udp$' --output-on-failure` passed on native Winsock.
In Windows MSYS2 a strict GCC C99 build of the POSIX adapter, linked with the C++20 loopback
test and `-pthread`, also passed. The first GCC link explicitly linked Winsock and failed
because that GCC targets Cygwin; the POSIX-only link passed. Logs and GCC binaries are in
`build/m018/`. Linux and macOS runtime behavior has not been measured here.

### R-020 Interrupted baseline and Linux UDP check, 2026-12-15

The baseline command in HANDOFF passed four PS2Build variants and all suite steps through
disc boot. MMCE slot 1 and slot 2 missing-device checks passed. The run ended during the
MMCE driver check. The final MMCE result, saves-mmce, crash, recovery, soak and feature
matrix were not recorded. Logs remain in `runtime/ps2/build/resume-baseline/logs/`.

M-018 passed IPv4 UDP loopback on Ubuntu WSL2 with GCC 15.2, strict warnings,
AddressSanitizer and UndefinedBehaviorSanitizer. The root filesystem reported a read-write
mount. The OS-specific test log is `build/m018/linux.log`.

### R-021 M-013 private PCSX2 Ethernet, 2026-12-15, `fad08a3`

`node tests/emulator/netprobe.mjs <host Wi-Fi private IPv4> runtime/ps2/build/m013-probe`
built both PS2Build targets without warnings. The private Sockets backend completed DHCP.
The empty nonblocking receive passed, and 32-byte and 1,200-byte round trips both succeeded on
their first attempt. The logged RTTs were 30,190 and 15,161 microseconds for these two samples.
The prototype closed the socket. The harness restored the private settings and stopped PCSX2.

IOP free fell from 1,761,536 to 1,526,272 bytes (235,264 bytes), and the largest free block
fell from 1,760,000 to 1,510,912 bytes. The sampled EE heap break rose 8,192 bytes within
the Ethernet ELF, and was 11,712 bytes above the control's before-network sample. EE static
load delta was 369,216 bytes (R-013). These are emulator measurements on a standalone probe.
They do not cover an integrated game's resource use or peak allocation between samples.

### R-022 M-013 retail host harness, 2026-12-15, `4de9822`

Ran `node --check tests/emulator/netprobe.mjs`. The `--retail` path produced both
PS2Build ELFs and their checksum entries. A local host simulator sent both expected
datagrams to the actual responder and verified byte-identical replies and exit 0.
Reran the default harness through private PCSX2, with 32- and 1,200-byte echoes passing.
Outputs are in `runtime/ps2/build/m013-retail-smoke/` and
`runtime/ps2/build/m013-probe-rerun/`. No physical PS2 was used in these runs.

### R-023 M-018 integration and independent review, 2026-12-15

The Windows MSVC Release build and full `ctest --test-dir build -C Release --output-on-failure`
passed 23/23 before the focused socket inheritance fix. Independent review at `727d1e4`
verified the UDP target and offline build graph, and reproduced native Windows handle
inheritance. It also flagged the fork/exec race in the POSIX fallback. In `027500b`, Winsock
uses `WSA_FLAG_NO_HANDLE_INHERIT`, and POSIX uses atomic `SOCK_CLOEXEC` where available.
Platforms without that flag use `fcntl` as before. The new descriptor assertion and
loopback tests passed on MSVC, strict GCC in MSYS2, and GCC 15.2 with ASan/UBSan on Ubuntu WSL2.
See [the review report](tasks/M-019-progress.md) for the review evidence.

### R-024 M-007 review follow-up, 2026-12-15, `0b08838`

The same-model worker retry passed five selected MSVC CTest cases, the independent PAK
oracle and the staged PS2Build GCC build. `python tests/fixtures/check_export_elf.py
build/Release/p2cook.exe build/m017-ps2/build/review-fix/bin/game.elf` verified the
12-byte ELF section after linker garbage collection. CLI export succeeded for folder
and ISO with the compatible ELF. Fourteen invalid or mismatched cases were rejected
for both output types, preserving the existing outputs. The shared parser tests also
covered understated requirements. Editor and PCSX2 integration remain pending.

### R-025 Pre-PAK 6 baseline complete across two PCSX2 runs, 2026-12-15

R-020 recorded 31 passing steps through disc, including four PS2Build variants. The
coordinator then ran the six remaining steps with the unchanged PAK 5 staged runtime:
`mmce.mjs`, `saves.mjs <p2cook> mmce`, `crash.mjs`, `recovery.mjs`,
`soak.mjs <p2cook> 8 18` and `features.mjs`, all with the MSVC Release cooker.
All six passed, including ten feature variants and the no-save script case. Logs:
`runtime/ps2/build/resume-baseline-tail/`. No shared emulator was used.

### R-026 PAK 6 desktop integration, 2026-12-15, code of `3596e95`

`cmake --build build --config Release --parallel 2` built the editor, cooker and tests
without warnings. `ctest --test-dir build -C Release --output-on-failure` passed 23/23
in 66.66 seconds. The integration cooker also passed `check_export_elf.py` with the
worker's real PS2Build ELF, including folder and ISO export and mismatched ELF rejection.
Logs: `build/pak6-integration/`. The combined private PCSX2 suite is still running.

### R-027 M-020 worker checks, 2026-12-15, candidate `1f0b84c`

Strict GCC C99 and MSVC AddressSanitizer builds passed. Focused CTest passed 2/2 (`net`
and `session`). In-process tests covered handshake, loss, failed sends, timer and
sequence wrap, reordering, capacity and rejecting invalid or mismatched traffic. On
both host compilers the client was 72 bytes, each slot 48 bytes and the 16-slot
server 784 bytes, with no global data or BSS. The engine and default export source
lists have no session dependency. Independent review and integration remain pending.

### R-028 M-020 real UDP smoke, 2026-12-15, candidate `1f0b84c`

The coordinator linked the candidate C99 codec, window and session objects with
the host UDP adapter and `build/m020-wire/check.cpp`. GCC/G++ in Windows MSYS2
built with strict warnings enabled. Two actual IPv4 loopback clients established
different sessions and server player slots through the existing API. The scratch
test used `127.0.0.1` and ephemeral ports. Gameplay server and console networking
remain separate work.

### R-029 PAK 6 default PS2 image size, 2026-12-15

Compared the baseline and PAK 6 private suite `vu/bin/game.elf` with the matching PS2Build
GCC `size` and `readelf -W -l` tools. Default runtime staging and profile were unchanged.

| Bytes | PAK 5 | PAK 6 | Delta |
|---|---:|---:|---:|
| ELF file | 1,893,888 | 1,899,868 | +5,980 |
| Text | 293,712 | 294,620 | +908 |
| Data | 268,316 | 268,316 | 0 |
| BSS | 10,394,340 | 10,394,340 | 0 |
| EE load segment in memory | 10,956,644 | 10,957,668 | +1,024 |

This is a static build measurement. The combined private PCSX2 candidate suite is still
running. Its 13 editor/VU1/EE comparison scene summaries match the pre-PAK baseline.
Hardware execution remains pending.

### R-030 M-021 independent handshake review, 2026-12-15, candidate `1f0b84c`

Strict GCC, a READY reorder probe and MSVC AddressSanitizer CTest 2/2 passed.
The review found that receipt history could name a legitimate sequence while the head
named an unsent packet. The server also accepted an ACK_ONLY before it had sent its
first successful reply. See [the review](tasks/M-021-progress.md) for exact checks and
the required changes. M-020 remains open.

### R-031 M-020 reviewed ACK-head follow-up, 2026-12-15, `6b74706`

The worker reproduced the client and server failures, then checked that ACK heads describe
successful outgoing sends before updating the session. Focused tests cover rejected bad
heads, READY with and without a receipt, successful receipt reordering, and sequence wrap.
Strict GCC and MSVC AddressSanitizer CTest 2/2 passed. Client, slot and 16-slot server
sizes remain 72, 48 and 784 host bytes. See the [worker report](tasks/M-020-progress.md).

### R-032 M-020 integration, 2026-12-15, `98efa54`

Reconfigured the Windows Release build, rebuilt `p2e_net_tests p2e_session_tests
p2e_udp_tests` with CMake and ran full Release CTest. All 24 passed in 62.76 seconds.
Rebuilt the integrated session object into the R-028 smoke harness: two real IPv4
loopback clients again established distinct sessions. PS2Build GCC's `nm` on the PAK 6
default suite ELF found no codec, session, UDP, lwIP or NETMAN symbols. Build logs:
`build/m020-integration/`. There was no console session test.

### R-033 PAK 6 combined native and emulator suite, 2026-12-15, code of `3596e95`

`powershell -NoProfile -ExecutionPolicy Bypass -File tests/emulator/suite.ps1
-OutDir runtime/ps2/build/pak6-integration -Cook build/Release/p2cook.exe
-Editor build/editor/Release/mercury-engine.exe` logged 37 passing steps and
`PASS combined emulator suite`. Results include four PS2Build variants, all render
comparisons, streaming, boot media, saves, recovery, short soak and the feature matrix.
Output is in `build/pak6-integration/emulator.log` and
`runtime/ps2/build/pak6-integration/logs/`. Verified the private PCSX2 instance is stopped.
Retail hardware remains pending.

### R-034 M-008 worker verification, 2026-12-15, candidate `d34967d`

The MSVC Release cooker and host tests passed on both sides, with 21/21 cases per build.
The worker's identical instrumentation on before/after sources compared 12,850 simulation
replay hashes and 2,016 headless hashes, with all 14,866 matching in order. PS2Build GCC
staged builds passed with both new objects in the split build. EE text grew 296 bytes and
data/BSS were unchanged. The task branch's progress report has exact commands and log paths.
Coordinator editor and private PCSX2 checks remain pending.

### R-035 PAK 6 private PCSX2 benchmark gate, 2026-12-15

`node tools/benchmarks/run.mjs build/Release/p2cook.exe --windows 8
--out build/pak6-benchmarks/current.json` and
`node tools/benchmarks/check.mjs build/pak6-benchmarks/current.json` passed on the
PAK 6 integration runtime. The checker reported 11 scenes, zero regressions against
the committed reference. All scenes reported 59.9 FPS and zero late frames.
The 1,500-entity scene had 5.76 ms median work and 7.34 ms maximum work.
Local logs, results and gate output are in `build/pak6-benchmarks/`.
These timings characterize only the private emulator run.

### R-036 M-022 independent world split review, 2026-12-15

Review `d50ba73` found no blocking source issues at M-008 candidate `d34967d`. Restoring
the moved blocks, original names and linkage reconstructed all 957 lines of baseline
`world.c` after line-ending normalization. The reviewer independently compared the two
replay trace pairs byte for byte and checked both PS2Build staged compiler manifests.
Replay hashes cover simulation state. Rendering and integration are checked separately.
See [the review](tasks/M-022-progress.md) for exact checks and coverage limits.

### R-037 M-010 collision worker candidate, 2026-12-15, `fed192d`

MSVC Release focused first-person, replay and collision tests passed 3/3. Strict GCC C99
compiled changed runtime sources without warnings. Host fixtures cover the 55/60/70-degree
floor-support defect, falling onto steep faces, and radius 0.05 walls and moving boxes
approached from both directions. For the 128×128 diagonal fixture, cell visits fell from
16,384 to 382 and triangle reference tests from 67,156 to 1,624. The candidate uses bounded
substeps and local scratch. PS2 and independent review remain pending.

### R-038 M-008 candidate private PCSX2, 2026-12-15, `d34967d`

`node tests/emulator/compare.mjs` compared the split PS2Build VU ELF against the verified
PAK 6 editor and EE reference. All 13 summaries match R-033, each VU/EE image comparison
reported mean 0.00 and 0.00% above threshold. A separate `heartbeat.mjs --platformer` run
passed at frames 60 and 120 with the same five batches, four binds and 66 sprites.
Logs are `build/m008-integration/compare.log` and `platformer.log`.

### R-039 M-008 integrated Windows host, 2026-12-15, `bd8ae5d`

Reconfigured with CMake, rebuilt Release editor and tests with `--parallel 2`, and
ran `ctest --test-dir build -C Release --output-on-failure`. All 24 passed in 50.14
seconds, including the golden and replay tests. Logs are `build/m008-integration/`.
PS2Build, rendering and platformer evidence are in R-034, R-036 and R-038.

### R-040 M-010 private PCSX2 walkthrough A/B, 2026-12-15

The M-008 integration baseline and a PS2Build GCC stage with the three M-010 source
files from `fed192d` completed the same scripted first-person walkthrough in
1,711 updates, with three collectibles, zero respawns and one restart. The first
candidate launch was interrupted. Its retry passed with the same private instance.
The usual `tests/emulator/walkthrough.mjs` built the baseline. The replayed copy
`build/m010-integration/walkthrough-candidate.mjs` stages only the candidate collision,
FPS and query files before running the same build and assertions.

Across 27 matched telemetry windows (frames 120–1680), the median window update
was 173 → 202 µs and the median window work was 713 → 747 µs. Maximum work was
2,871 → 2,934 µs. Both logged zero late frames and zero dropped ticks. Full local
telemetry and command outputs are in `build/m010-integration/`.

## Not tested

Any console. Benchmark gates on the merged tree since M-002. Linux and macOS since these changes
(nothing pushed, so CI has not run). The full emulator suite since `be73a37`.

### R-041 M-023 independent collision review, 2026-12-15

The separate GPT-6.2 Sol reviewer pinned M-010 at `fed192d` and committed the
[full findings and commands](tasks/M-023-progress.md) at `a01d33f`. Release collision,
first-person, replay and platformer checks passed. Independent strict GCC source probes
reproduced both original B-003 fixes and identified seven follow-up findings covering
translated wall entry, capped falls, finite triangle features, segment endpoints,
separating overlap, numeric bounds and legacy ray ties. Diagonal candidate counts matched
R-037. The initial candidate is held for revision and independent verification.

### R-042 M-011 pre-migration ROM memory card baseline, 2026-12-15

On integrated runtime `bd8ae5d`, `node tests/emulator/saves.mjs (Resolve-Path build/Release/p2cook.exe).Path`
built the ELF with PS2Build GCC and passed all nine private PCSX2 cold-boot cases.
Fresh, restart, latest, corrupt-copy fallback, absent device, unformatted, full,
repair and blocked-target checks all passed. The private emulator stopped after the run.
The capture `build/m011-integration/legacy-slot1a.sav` is the 288-byte first save from
this run. Python `struct` and `zlib` verified game ID `4a0b5177`, sequence 1, scene
`cc0a9066b6021a5c`, variables 0 and 63 equal to 37 and -9, and CRC-32 `86ff1435`.
SHA-256 is `4512fef20ea0c18e06b4497e76ab1fdcab5f87af5f18cf9edbc3fbbaff844dd3`.
Transcript: `build/m011-integration/legacy-saves.log`. Retail hardware remains pending.

### R-043 M-024 game message codecs, 2026-12-15

Claude reviewed `ee2eea3`, written by Codex: exact lengths, signed fields, reserved bytes and
the input mask, which equals the union of the twelve `P2E_PAD_*` bits. `session.c` accepts only
HELLO, READY and ACK_ONLY, so the new kinds cannot change session state. A separate MSVC
`-DP2E_ASAN=ON` build in `build/asan-m024/` passed `net` and `session` (2/2). The test programs
need the MSVC `clang_rt.asan_dynamic-x86_64.dll` directory on `PATH`; without it they exit
`0xc0000135` before running. The only build warnings were MSVC's note that the sanitizer build
had no debug information. Follow-up for M-012: the session idle timer is refreshed only by
READY and ACK_ONLY, so gameplay traffic must refresh it.

### R-044 M-011 save schema 2, 2026-12-15

Merged as `8489c82` (candidate `c5d0d83`; Codex started it, a Claude worker finished it,
the Claude coordinator reviewed it). MSVC Release editor build without warnings and CTest
24/24. In the integration worktree's private PCSX2 instance: `saves.mjs` passed with the ROM
card drivers and with `mmce`, and `recovery.mjs` passed (save, audio, retry, group, damaged
data, partial module startup). Logs are in `build/m011-integration/`. Retail hardware and a
full emulator suite were not run.

### R-045 M-009 candidate checks and review, 2026-12-15

Candidate `33856d9`. The Codex worker ran out of usage during its final checks. The
coordinator confirmed that its logs postdate the last source edit: traces identical to the
base (12,850 and 2,016 hashes), CTest 22/22 and the AddressSanitizer actor run passed. A fresh
PS2Build GCC build linked without warnings, 42 compile entries valid, +424 bytes of EE text,
data and BSS unchanged. The separate Claude reviewer found no blocking defect
([review](tasks/M-025-progress.md)); 16 of 23 one-line mutations passed the actor fixture,
which is being extended.

### R-046 Merged M-009 and M-010, 2026-12-15

Integration at `49e2569`. MSVC Release editor build without warnings, CTest 25/25. A targeted
subset in the private PCSX2 instance passed: `platformer`, `roundtrip`, `restart`, `dense` and
`transforms` scene checks, `gameplay.mjs` and `walkthrough.mjs` (1,711 updates, 3 collectibles,
0 respawns, 1 restart, as R-040). Output: `runtime/ps2/build/targeted-49e2569/`. The default
ELF is 305,444 text, 268,316 data, 10,394,660 BSS bytes.

Walkthrough medians over the 27 windows of R-040 (frames 120-1680), PCSX2 only:

| | Before M-010 | `fed192d` | Merged |
|---|---:|---:|---:|
| Update, us | 173 | 202 | 285 |
| Frame work, us | 713 | 747 | 831 |
| Largest frame work, us | 2,871 | 2,934 | 3,246 |
| Late frames, dropped ticks | 0 | 0 | 0 |

The merged column also includes M-009 and M-011. The update cost is tracked as M-027. The
first run of the scene checks used a faulty local script (wrong mode argument) and proved
nothing; they were rerun. The full emulator suite and any console were not run.

### R-047 M-009 actor fixture follow-up, 2026-12-15

`71c2001` extends `test_actors.cpp`. The reviewer's harness now catches all 23 one-line
mutations (7 before) and 4 added ones; no engine source changed. On the merged tree
`core.actors`, `collision`, `replay`, `platformer` and `firstperson` passed (5/5).

### R-048 M-027 cheaper collision casts, 2026-12-15

Codex candidate `9e1b893` (code `4b180d8`), reviewed by the Claude coordinator and merged as
`a349c89`. MSVC Release editor build without warnings, CTest 25/25. `walkthrough.mjs` passed
twice in the private PCSX2 instance (1,711 updates) with identical telemetry. Medians over the
27 windows of R-040: update 252 us (285 before this change, 173 before M-010), frame work 783 us
(831, 713), largest 3,154 us, no late frames or dropped ticks. Logs:
`runtime/ps2/build/m027-a349c89/`. No check in `fps.c` was removed. Console not run.

### R-049 M-012 headless server and review M-028, 2026-12-15

Claude implemented `4784fda`; its report has the loopback, loss, sanitizer and offline symbol
results ([M-012](tasks/M-012-progress.md)). The Codex review found two client bugs and two
smaller gaps ([M-028](tasks/M-028-progress.md)); its fixes `54b99e7` were reviewed by the
Claude coordinator. After the merge: MSVC editor build without warnings, CTest 27/27
(including `netgame` and the loopback `netplay` run), no Winsock import in
`mercury-engine.exe` or `p2cook.exe`. Sanitizer and PS2 symbol checks were not repeated on the
fixes, which touch no PS2 input. Not run: two machines, macOS, long soak, hardware. Commands
stop applying at about 133 ms round trip (M-030).

### R-050 Review M-031 of the M-014 candidate, 2026-12-15

Claude reviewer, candidate `835c3e8`, report `19a6a71`. Disposition: changes requested.

- Ran: ASan CTest 23/23 (editor off), editor CTest 26/26 with no `warning C` lines, the pak6 and
  pak7 inspectors, a PS2Build link, PAK mutation and layout fuzz under ASan with no report.
- Not run: EE size comparison, emulator, hardware.
- High: two scenes using one font draw wrong in the editor (screenshots).
- Medium: a damaged TTF segfaults `p2cook` and the editor; a zero-size PAK entry at a group end
  passes a streamed load and is dereferenced (older than M-014).
- Medium-low: bitmap text over 31 bytes is cut with no warning; 28 of 41 one-line removals
  survive `core.text`. Two low editor findings.

### R-051 M-014 merged, full emulator suite, 2026-12-15

Merge `0a3c7e3` (candidate `e2c0115`), then `tests/emulator/compare.mjs` with a new cooked-text
view. Windows, MSVC Release, PS2Build GCC, private PCSX2 instance.

- Host: 0 warnings, CTest 28/28.
- Full `tests/emulator/suite.ps1`, output `runtime/ps2/build/suite-m014`: all 38 steps passed.
- Picture: 14 viewpoints; VU1 and EE pictures identical. In the text view the letters overlap the
  editor's Game view by 0.87 (3,968 preview pixels, 3,894 on PS2); mean difference 4.23.
- ELF text/data/bss 309,324 / 268,316 / 10,394,660 (text +3.4 KB over the merge base).
- Walkthrough, run once more for timing: update 252 us, work 784 us median, max 3,034, 0 late or
  dropped (R-048: 252, 783, 3,154).
- Editor, by screenshot: the M-031 two-scene project draws both fonts correctly.
- The reviewer's removal mutations, adapted: 38 of 47 caught. The survivors are three UTF-8 ones
  (the test keeps its own copy of the header; its asserts cover those inputs) and six that
  duplicate another check or enforce a layout rule without a memory hazard.
- The new TrueType checks, mirrored in a script, refuse none of 331 installed Windows fonts.
- Not run: website build (Python `markdown` not installed), console, macOS, Linux.

### R-052 M-030 command lead, 2026-12-15

Candidate `cae7fcb` (report `6f5ac54`), coordinator review, merged `e846a9e`.

- Here, on the merge: MSVC Release 0 warnings, CTest 28/28. Net, session, UDP, netgame and
  netplay 5/5 under MSVC AddressSanitizer.
- `p2e_netgame_tests`, in-process transport, no loss: each slot applied 200 of 200 ticks of its
  own commands at 0 to 24 ticks each way (0 to 800 ms RTT) and after steps up and down. At 60
  ticks RTT nothing applies and `rtt_limited` counts why.
- Worker's own runs, not repeated here: GCC ASan/UBSan 5/5 and strict C99 in WSL.
- 296 more bytes per client. Wire format and server unchanged.
- Not run: two machines, a real slow link. PS2 and emulator not affected (host-only code).

### R-053 M-029 menus, targeted run, 2026-12-15

Merge `82f15de`, coordinator review, then the highlight changed to orange. A targeted run, not the
full suite (last full pass: R-051).

- Host: MSVC Release 0 warnings, CTest 28/28.
- PCSX2: `gameplay.mjs` (Continue chosen with down and cross, save resumed),
  `compare.mjs --menu` (highlight on New Game only; mean 0.67) and the 14-view `compare.mjs`
  (VU1 build only). All passed, about 4 minutes.
- The bitmap menu letters overlap the editor by only 0.61 (one-pixel strokes), so that view's
  limit is 0.55. The picture was also checked by eye.
- Worker's own runs, not repeated here: WSL ASan/UBSan 25/25; EE text +1,544 bytes and the world
  +8 bytes.
- Not run: `suite.ps1` (its new `compare-menu` step has run only by itself), EE-only picture
  comparison, console.

### R-054 M-026 windowed desktop client, 2026-12-15

Codex commits `071bf2d` and `d426945`; verification finished by the coordinator after Codex hit
its usage limit. Coordinator review, merged `5168320`. Windows, MSVC Release.

- 0 warnings, CTest 28/28. Net tests 5/5 under AddressSanitizer.
- `tools/netplay/desktop-demo.mjs --check`: server and two windowed clients on 127.0.0.1, both
  actors moved, both clients and both screenshots agree with the server's final positions.
- Worker's own runs, not repeated: WSL ASan/UBSan 5/5. Its Linux Xvfb CTest had not reported.
- Not tried: a person playing, a physical gamepad, two computers, macOS, Linux windows.

### R-055 Phase P1 closing run, 2026-12-16

Code at `5168320`. Windows, private PCSX2 instance, no other build or emulator of ours running.

- Full `tests/emulator/suite.ps1`, now with `compare-menu`: all 38 steps passed. Output
  `runtime/ps2/build/suite-p1-close`.
- `tools/benchmarks/run.mjs` and `check.mjs`: 11 scenes, 0 regressions, no late frames. Result
  `build/p1-close-bench.json`.
- Not run: console, macOS, Linux, two computers, anyone listening to the audio.

### R-056 M-032 combat core, targeted run, 2026-12-16

Claude worker commits `15da8e8`, `33d7045`; coordinator review; merged `e388f3b`.

- Here, on the merge: MSVC Release 0 warnings, CTest 28/28; PCSX2 `combat.mjs` (PS2 outcome
  equals the host's) and `gameplay.mjs` passed.
- `p2e_hitscan`, 32 targets and 2,700 static triangles, PCSX2 cycle counter (no cache model, not
  hardware): around the player 166 us average, 424 us worst; across the level 275 / 377 us. The
  static ray alone costs about as much, so the grid walk dominates.
- Worker's own runs, not repeated: MSVC ASan 25/25, `walkthrough.mjs`. EE text +3.0 KB when all
  calls are linked, 4 bytes per entity.
- Not run: full suite (last pass R-055), console.

### R-057 M-033 navigation, full suite, 2026-12-16

Claude worker commits `4659c6b..2484d78`; coordinator review; merged `d61292c`.

- Here, on the merge: MSVC Release 0 warnings, CTest 28/28.
- Full `tests/emulator/suite.ps1`, output `runtime/ps2/build/suite-m033`: all 41 steps passed,
  including `enemy` (the PS2 outcome equals the host's).
- Path search, PCSX2 cycle counter (no cache model, not hardware): worst step 194,255 cycles
  (0.66 ms, one step across an open 128x128 grid); no way across that grid takes 222 steps.
- ELF text/data/bss 312,980 / 268,316 / 10,394,660 (text +3.6 KB since R-055, M-032 and M-033
  together with the scripted calls not linked).
- Walkthrough, run once more for timing: median of the one-second windows update 245 us, work
  770 us; worst work 3,034 us before the closing restart; 0 late (R-051: 252, 783, 3,034).
- Worker's own runs, not repeated: MSVC ASan 25/25, `inspect_pak8.py`.
- Not run: console, editor checkbox clicked by hand, cooking time on a large uneven level.

### R-058 M-034 FPS arena slice, targeted run, 2026-12-16

Codex worker commits `bf54761..41fbfff`; coordinator review; merged `fda00e7`.

- Here, on the merge: MSVC Release 0 warnings, CTest 29/29 (new `core.arena`), MSVC ASan 26/26.
- PCSX2 `arena.mjs`: a 616-step match from scripted pad input prints the host's result line
  (score 5:0:1:1, kills with both weapons, one death and respawn). 615 presents, 0 late, 0 dropped
  ticks; work 1.43 ms average, 3.45 ms worst; with all bots alive and up to 3 projectiles flying
  1.51 / 3.18 ms. Emulator figures, not hardware.
- Looked at the worker's PCSX2 and editor screenshots, and a new editor screenshot.
- Not run: full suite (last pass R-057; no format, loader or renderer change), a match played by
  a person with a pad or keyboard, console.

### R-059 M-035 dialogue, inventory and quests, full suite, 2026-12-16

Codex `f4e45fd`, its uncommitted work as `8e3301c`, then Claude worker `6f7a84e..eba0aee`;
coordinator review; merged `ca9b766`.

- Here, on the merge: MSVC Release 0 warnings, CTest 29/29.
- Full `tests/emulator/suite.ps1`, output `runtime/ps2/build/suite-m035`: 41 of 42 steps passed.
  `compare-menu` failed: the editor capture counted frames, vsync was not pacing this session
  (about 4,000 frames a second) and the title was still fading in. Not caused by M-035.
  `c282349` steps one tick a frame while capturing; the step rerun on that commit passed (letter
  overlap 0.61, as before). The other 41 steps were not repeated after `c282349`, which changes
  only the editor's screenshot mode.
- PCSX2 `dialogue`: the host's result line, with a memory card save and load; 1,344 arena and 436
  `P2eGame` bytes, 952 PAK bytes of game data, submit 99 us average with a dialogue open.
- Default game ELF text/data/bss 318,740 / 268,316 / 10,396,324 (R-057: 312,980 / 268,316 /
  10,394,660; M-034 adds no default code but its call).
- Looked at the worker's editor screenshots.
- Worker's own runs, not repeated: MSVC ASan 26/26, `inspect_pak9.py`.
- Not run: console, typing into the data window's fields, Linux, macOS.

### R-060 M-039 arena replication and M-036 RPG slice, 2026-12-16

Claude workers: M-039 `cff65e9..b39eb4a`, M-036 `d26e921..8e29f74`; coordinator review; merged
`93407e1` and `4bc0c98`, warning fix `6e28270`.

- Here, on the combined merge: MSVC Release 0 warnings, CTest 31/31 (new `netarena`, `core.rpg`),
  rerun after `6e28270`.
- M-039 broke the `dialogue` and `enemy` checks: the new `view` field drew
  `-Wmissing-field-initializers` on behaviour tables written by position, as 0.1.0 scripts may be.
  `6e28270` silences that warning inside `P2E_REGISTER` only; both fixtures are unchanged.
- PCSX2, targeted: `walkthrough`, `gameplay`, `arena` and `rpg` passed on `4bc0c98`;
  `dialogue`, `enemy` and `combat` passed on `6e28270` (the fix changes no code generation).
  Arena: the same result line, 615 presents, 0 late, work 1.49 ms average, 3.60 ms worst. RPG:
  both rule sets give the host's two lines with a memory card save and load; 6,890 frames, 0 late,
  work 0.68 ms average, 2.64 ms worst; the two card writes stall 0.36 s average, 0.55 s worst.
  Emulator figures, not hardware.
- A first background run of these checks reached its 40-minute limit having run none of them (no
  logs, no processes); the cause is not known. They were then run in the foreground.
- Looked at the workers' two-client arena screenshot, RPG console and editor screenshots.
- Workers' own runs, not repeated: MSVC ASan 27/27 on each branch; the impaired loopback match
  (`netarena` also runs it in CTest); a windowed two-client match over loopback UDP.
- Not run: full suite (last pass R-059; no format or loader change), ASan on the combined tree,
  a person playing either game, a second computer, a gamepad with the arena clients, console,
  Linux, macOS.

### R-061 M-037 skeletal animation, 2026-12-16

Claude worker `f9e9154..f0a1cbf`; coordinator review; merged `be93868`; cooker warning `74d7aa1`;
test fix `0088eb6`.

- Here, on `74d7aa1`: MSVC Release 0 warnings, CTest 32/32 (new `core.skinning`); ASan 29/29
  (no editor in that tree).
- Full `tests/emulator/suite.ps1`, output `runtime/ps2/build/suite-m037`: 43 of 44 steps passed.
  `skinning` itself printed PASS, but the suite fails a step that prints `warning:`, and the new
  cooker advice printed it for the 12,096 and 12,288 vertex cost scenes. `0088eb6` makes the check
  assert that advice itself; the step rerun passed. The other 43 steps were not repeated:
  `0088eb6` changes only that test.
- PCSX2 `skinning` (rerun): console against host positions within 0.000001 m, normals within
  0.0000004; console picture against the editor's Play view 0.38 levels of 255 mean difference,
  silhouettes 94% the same (55% for the bind pose); VU1 and EE pictures identical. Skinning 1.46,
  4.11 and 12.05 ms a frame at 1,008, 4,032 and 12,288 vertices, no late frames; twelve
  characters of 1,008 vertices 17.49 ms, all 60 frames late (30 Hz). Emulator figures.
- Review: the skinned streams are written before the `FlushCache(0)` that precedes every VIF1
  kick (`runtime/ps2/ee/vu.c`). PCSX2 does not model the data cache, so this rests on reading the
  code until a console runs it.
- Looked at the console, editor Play and bind pose screenshots. The test figure's gaps are in its
  source mesh.
- Not run: console, Linux, macOS, a character made in a modelling tool, adding the Skin component
  by double-clicking an asset, a person watching the animation move.

### R-062 M-038 audio mixing and voice priority, 2026-12-16

Claude worker `68adb55..cc48699` from `d158d9e`; coordinator review; merged. The merged code is the
worker's tree; only records differed.

- Here, on the merge: MSVC Release 0 warnings, CTest 32/32; ASan 29/29 (no editor in that tree).
- Private PCSX2, each exit 0 with no `warning:` or `error:` line: `mixer` (new; 71 voice lines and
  20 SPU2 volume register lines match the host; worst audio step 24 us, emulator figure),
  `streaming`, `features`, `walkthrough`, `gameplay`, `arena`, `rpg`. The full `suite.ps1` was not
  run. Instance stopped.
- The `samples/listening` project opened and ran in editor Play here; the screenshot shows part 1.
- Worker's runs, not repeated here: `dialogue`, `enemy`, `combat`, `disc`, `mmce`, `recovery`,
  `soak`; ASan editor on the listening project; default ELF 2,201,864 to 2,233,184 bytes
  (stripped +2,304); audio-off build links.
- **Not heard by anyone.** The checks compare voice choices and registers, not output samples.
  Not run: console, Linux, macOS.

### R-063 M-041 looping effects and music fades, 2026-12-16

Claude worker `ca57b08..c23c90f` from `5286a22`; coordinator review; merged `529ff03`.

- Here, on the merge: MSVC Release 0 warnings, CTest 32/32; ASan 29/29 (no editor in that tree).
- Private PCSX2, each exit 0 with no `warning:` or `error:` line: `mixer` (125 voice, 60 volume
  register, 18 envelope and pitch and 181 of 181 fade lines match the host; worst audio step
  36 us, emulator figure), `streaming`, `features`, `walkthrough`, `gameplay`, `arena`, `rpg`.
  The full `suite.ps1` was not run. Instance stopped.
- The extended `samples/listening` project opened and ran in editor Play here.
- Worker's runs, not repeated here: `combat`, `enemy`, `dialogue`; ASan with the editor, 32/32;
  70 s of editor Play under ASan; default ELF 2,232,548 to 2,262,060 bytes (stripped 598,256 to
  602,608); audio-off build links; spectrum of a desktop recording shows the parts in order.
- **Not heard by anyone.** Not run: console, Linux, macOS.

### R-064 M-040 events, attachments and root motion, 2026-12-16

Claude worker `3f5ab23..14a6310` from `f7e9334`; coordinator review; merged `8dfcbe9`. The merged
code is the code the worker tested (`git diff ff54845 8dfcbe9` differs only under `docs/`).

- Here, on the merge: MSVC Release, no warnings outside `_deps`, CTest 33/33; ASan 30/30 (no
  editor in that tree).
- Private PCSX2, each exit 0 with no `warning:` or `error:` line: `anim` (new), `skinning`,
  `features`, `gameplay`. Instance stopped.
- Worker's full `suite.ps1`: all 46 steps passed. Its 47 logs were read here as UTF-16 and have no
  `warning:`, `error:` or `FAIL` line. In `mercury-anim-extras`,
  `runtime/ps2/build/suite-m040/logs`.
- Worker's figures, emulator only: 36 events on the same steps as the host; root motion within
  2.4e-7 m and attached matrices within 0.00011; 16 attached entities about 20 us each; default
  ELF stripped 602,608 to 607,856 bytes (skinning off: 595,952 to 596,336).
- Not run: console, Linux, macOS. The new Inspector controls were not clicked by a script.

### R-065 M-042 gizmo drag, 2026-12-16

Commit `f56a19e`, coordinator. MSVC Release, no warnings outside `_deps`, CTest 33/33.

- Before the fix, a scripted drag on the Pillar's X arrow (golden project, `hall`) left its saved
  transform unchanged.
- After it, scripted editor drags and the saved scene: move, rotate and scale change only their
  part of the transform; one `--undo` restores it; two drags and one undo keep the first. A click
  without movement changes nothing; a click selects; a drag across the view leaves the panels in
  place. In `yard`, dragging a 2D entity and painting tiles work and each undoes in one step.
- The first version of the fix split a paint stroke into two undo steps; the paint check caught it.
- Not tested: right and middle drag (orbit, pan) and the wheel, which `--drag` cannot send; no
  person used it. No automated test covers the viewport. Linux, macOS not run.

### R-066 M-043 models with several textures, 2026-12-16

Claude worker `f3b3c44..1cd66e1` from `3c2ed03`; coordinator review; merged `67afdf8`, then
`afd3f70` removed one unused member.

- Here: MSVC Release, no warnings outside `_deps`, CTest 34/34; ASan 31/31 (no editor in that
  tree).
- The seven project templates cooked with the pre-merge and the merged `p2cook` are identical.
- Private PCSX2: `atlas` (new) exit 0, no `warning:` or `error:` line; editor and console mean
  difference 1.37 of 255, 1.80% of pixels over 24, in full colour and 8-bit indexed. Instance
  stopped.
- Worker's runs, not repeated here: `compare` (14 viewpoints, VU1 and EE identical),
  `compare --menu`, `indexed`; ASan with the editor, 34/34.
- Not run: the full suite, `skinning` and `anim` in PCSX2, console, Linux, macOS. A skinned model
  drawn from an atlas is tested on the host only.

### R-067 M-044 world sectors, 2026-12-16

Claude worker `185f1d2..1582f81` from `9a6d496`; coordinator review; merged `020d6a9`; two
coordinator fixes, `3b15afc` and `4755e40`.

- Worker, on `0dc594a`: full suite 48/48 (only tests and documents changed up to `1582f81`). Its
  49 logs, read here as UTF-16, show no failure. Not repeated here as a whole.
- Here, on the merge: MSVC Release, no warnings, CTest 35/35; ASan 32/32 (no editor in that
  tree). `sectors` exit 0 with the worker's figures (51-68 ms, no late frame, damaged sector
  survived); console and editor pictures viewed side by side and match.
- Here, the same level **from a disc image** on the merge: loads about 0.72 s, one late frame in
  3 of 4 loads; `disc walk platformer` passed. Cause: the `present` and `perf` report lines
  waited for the read in flight.
- After holding those lines, the disc run **crashed** at the fifth load, 4 runs of 4 (TLB miss in
  `_request_end`, then silence). A log of every RPC call showed the reader's lock call waiting in
  the sound module's server while the main thread sent a command to the same server. The
  defect is in the merged code, not in the report fix, which only moved the timing.
- After both fixes: `sectors` exit 0, now with a disc run: 5 loads of 0.59-0.75 s, no late frame,
  no underrun. Targeted, all exit 0: `features`, `streaming` (host, USB, card, damaged), `mixer`,
  `memory`, `profile`, `disc` (5 cases). MSVC, no warnings, CTest 35/35. Instance stopped.
- Not run: the full suite on the two fixes; sectors from USB or a memory card; injected read
  errors during a sector load; console; Linux; macOS. The check that sectors and music coexist
  is one camera path without sound effects.

### R-068 M-045 particles, sky and decals, and phase P2 closing run, 2026-12-16

Claude worker `52f0a07..eb51bb8` from `840f90c`; coordinator review; merged `8ae20ac`. The merge
holds the worker's code unchanged.

- Worker, after its last code commit: full suite 49/49, output
  `runtime/ps2/build/suite-m045` in its worktree; MSVC Release, no warnings; CTest and ASan 38/38.
  The suite's 50 logs, read here as UTF-16, flag only deliberate failure cases.
- Here, on the merge: MSVC Release, no warnings, CTest 38/38; ASan 35/35 (no editor);
  `inspect_pak13.py` passed.
- Here, `effects`: the first run stopped when a screenshot was taken of a window with no client
  area (the game's log shows no late frame). The second run passed with the worker's figures: 512
  particles 1,501 us of EE time, 1,659 us large and over the sides, 885 us on the canvas; picture
  mean 1.70 against the editor. Console and editor pictures viewed and match.
- Here, `tools/benchmarks/run.mjs` and `check.mjs`: 11 scenes, 0 regressions, no late frames.
  Result `build/p2-close-bench.json`.
- Not run: console, macOS, Linux, two computers, anyone listening to the audio. GS fill time of
  large transparent particles (PCSX2 does not model it).

### R-069 M-046 arcade vehicles, tracks and chase camera, 2026-12-16

Claude worker `328f5b8..7b9a94a` from `ee5241d`; coordinator review; merged `3a1e794`; review
fixes `380f8fd`, `843040b`.

- Worker: MSVC Release, no warnings; CTest and ASan 39/39; full suite 50/50 on `32801dd`, output
  `runtime/ps2/build/suite-m046` in its worktree (its later commits changed documentation only).
  Its logs, read here as UTF-16, flag only deliberate failure cases.
- Review found four faults in the worker's code. Each had a CTest check that failed before its
  fix: brake held at rest with reverse speed 0 crept the car forwards; a computer driver with a
  long stretch between checkpoints turned round after one; a car half way along a long leg was
  taken for being on another part of the track 16 m away; a stuck car was put back at the
  nearest point, which could be past what stopped it.
- After the fixes, here: MSVC Release, no warnings; CTest 39/39 and ASan 36/36 (no editor) on
  `380f8fd`; on `843040b`, which only shortens the track search, the vehicle, golden, replay,
  headless and document tests and the ASan vehicle tests again. `inspect_pak14.py` passed.
- Here, `vehicles` in PCSX2 on `843040b`: 8 computer cars, 2 laps, the desktop's finishing
  order, lap times within 0.13%, picture mean 2.07 against the editor, no late frame. 8 vehicles
  cost 439 us of EE time a frame (471 us on `380f8fd`; the worker measured 406 and 423 us).
- Not run: the full suite on the review fixes (they are in the vehicle code only); console; a
  physical pad in Play; keyboard driving by an automated test; macOS; Linux.

### R-070 M-047 racing template, 2026-12-17

Claude worker `0cd44c9..9e1db72` from `a04cd55`; coordinator review; merged; review fixes in the
commit after the merge. No runtime, loader, format or contract change.

- Worker: CTest 40/40, ASan 37/37 (no editor), `racing` in PCSX2 passed.
- Review: a rival that hit a wall after finishing was never given control back (script); the
  start banner was broken into strips in the console pictures, its squares lying 1 cm in front of
  the beam's own faces. Both fixed.
- Here, on the merge with the script fix: MSVC Release, no warnings; CTest 40/40; ASan 37/37.
  After the banner fix: build with no warnings, the racing and document tests, and `racing` in
  PCSX2 again.
- `racing` in PCSX2: menu to results by replayed pad input; the desktop's order and three laps
  for all 4 cars, every lap and finish within 1 step; 0 late frames of 4,873, EE work 2.5 ms
  average and 6.3 ms worst; best lap read back from the card after a restart. Pictures of the
  menu, countdown, race and results looked at. The banner is clean in the new countdown picture.
- The save at the results is a late frame of about 480 ms and the load at start one of 70 ms
  (the memory card stall in KNOWN_ISSUES).
- Not run: the full suite (no engine change); a console; a person playing or listening.

### R-071 M-048 PS2 network client, 2026-12-17

Claude worker `495b55b..c739f8e`; coordinator review; merged `00ac1f8`; no code fault found.

- Worker: MSVC Release, no warnings; CTest and ASan 42/42. Full suite on `3c5b22e`, output
  `runtime/ps2/build/suite-m048` in its worktree: 51 of 52, `sectors` failed with one late disc
  frame. Its logs, read here as UTF-16, flag only that and the deliberate failure cases. The
  worker traced it to the instance's `EthEnable = true`: the pre-M-048 build fails the same way
  with it on and passes with it off. After the suite only the network message font changed,
  rechecked with `network` alone.
- Here, on the merge: MSVC Release, no warnings; CTest 42/42; ASan 39/39 (no editor).
- Here, in PCSX2 on `09d2c90` with Ethernet off outside the network check:
  - `network`: a match to its result clean and with 305 datagrams dropped (a tenth), console and
    server final positions, variables and entity hash equal; server stopped, replaced and
    rejoined from the pad; missing and unfinished settings, no server, other game data and no
    adapter each said on screen. 0 late frames of 2,343, 2,352 and 600 connected frames; EE work
    1.19 to 1.26 ms average, 3.25 ms worst; IOP free 1,191,936; largest datagram 76 bytes.
    Pictures of waiting, playing, server gone and no server set looked at.
  - `sectors`: passed. `features`: passed, including that a build without the feature links
    none of the network code.
- Not run: the full suite on the merge (only the test scripts differ from the worker's code);
  console; a real network or second computer; a physical pad; link loss in the emulator (CTest
  covers it against a fake network); a network build with sectors or streamed music; macOS;
  Linux.

### R-072 M-049 prediction, lag compensation, four players, 2026-12-17

Claude worker `856f391..a415aec` from `76670cc`; coordinator review; merged `ab57937`; no code
fault found.

- Worker: MSVC Release, no warnings; CTest and ASan 42/42; full suite 52/52 on its finished
  code, output `runtime/ps2/build/suite-m049` in its worktree. Its logs, read here as UTF-16,
  flag only the deliberate failure cases. Host figures over an impaired in-process link are in
  `tasks/M-049-progress.md`: rewound shots on target in the shooter's view 40 of 40 (1 of 40
  without rewinding); 2, 3 and 4 players finish a match.
- Here, on the merge: MSVC Release, no warnings; CTest 42/42; ASan 39/39 (no editor).
- Here, `network` in PCSX2 on the merge: two players; two with 10% loss and 40 to 60 ms added;
  four with 5% loss and 30 to 40 ms; each to its result with the console in the server's final
  state; restart, settings and no-adapter cases passed. 0 late frames of 2,057, 1,965 and 2,071.
  Frame work 1.58 to 1.77 ms average, 7.4 ms worst; prediction 180 to 298 us average, 4.2 ms
  worst; interpolation 43 to 56 us average. Corrections 2 of 358, 9 of 300 and 1 of 343
  snapshots, at most 0.35 units, none snapped. Console download 5.3 to 7.0 KB/s. Four-player
  pictures looked at.
- Not run: the full suite on the merge (it is the worker's code); console; a real network or a
  second computer; more than one console at once; a person playing; macOS; Linux.

### R-073 M-050 network co-op role-playing, 2026-12-17

Claude worker `151eac0..336c510` from `40d9f5c`; coordinator review; merged `d9d3cde`; one fault
found in the pictures and fixed in `7084f3a`.

- Worker: MSVC Release, no warnings; CTest and ASan 43/43. Full suite 51/52 on its code
  (`runtime/ps2/build/suite-m050` in its worktree): `sectors` had one late frame in its disc run.
  It reproduced that on `40d9f5c` with the music start delayed 100 ms (M-052). The logs, read
  here as UTF-16, flag only that and the deliberate failure cases. Over an impaired in-process
  link, both rule sets reach the ending with disconnects and rejoins; 3.1 to 4.6 KB/s each way
  per client, largest datagram 275 bytes (`tasks/M-050-progress.md`).
- Here, on the merge: MSVC Release, no warnings; CTest 43/43; ASan 40/40 (no editor); `network`
  in PCSX2, co-op and arena boots, passed with no late frame outside a load; `rpg` passed.
- Fault: the co-op picture of one conversation showed an empty talk box. The rules close a
  conversation one tick before they leave the talk mode, so single player drew that for one frame
  and a snapshot could hold it for four ticks. A check in `netparty` that the box is never shown
  without a conversation failed before the fix and passes with it.
- Here, on `7084f3a`: MSVC Release, no warnings; CTest 43/43; ASan `core.rpg` and `netparty`;
  PCSX2 `rpg` and the co-op boots of `network` passed. Console as player 1, real time, clean:
  0 of 5,359 connected frames late, 620 us average, 2.6 ms worst. As player 2, turns, 10% loss,
  40 to 60 ms added, the desktop client leaving and rejoining: 0 of 6,861 late, 656 us average.
  4 scene loads each of one frame; 3.2 to 4.6 KB/s; EE heap high-water 12,316; the console and
  the desktop client ended in the server's state.
- Not run: the full suite on the merge or the fix; ASan of the other tests after the fix; the
  arena boots after the fix (it changes only the role-playing script and its test); console; a
  real network or a second computer; a person playing; a booted co-op export; macOS; Linux.

### R-074 M-051 network stress and impairment, 2026-12-17

Claude worker `1607982..da6aceb` from `fbd5267`; coordinator review and merge.

- Worker: MSVC Release, no warnings; CTest 43/43; ASan 40/40 (no editor). Runs of 30 minutes,
  13 stretches each (delay, jitter, loss, duplication, held datagrams, silences, server restarts,
  leaving and rejoining): both games at once on desktop, 1,225 arena and 602 co-op state checks,
  none differing; PCSX2 co-op 102,000 frames and two arena runs of 99,000 and 102,000 frames, 0
  late, 151 to 157 state checks each, none differing. Hostile traffic at 4,000 datagrams a second
  against Release and ASan servers passed. Tick times, frame work percentiles, bandwidth and
  memory are in `docs/BENCHMARKS.md` and `docs/MEMORY_BUDGETS.md`. Saved reports were read here
  and match. `suite.ps1` not run: the only shared runtime change is in the server half of
  `runtime/net`.
- Fault fixed: HELLOs from as many ports as there were seats, never completed, held every seat.
  `test_half_open` failed before and passes.
- Open: in the first PS2 arena run the console twice received nothing for about 5 to 11 s and
  rejoined after Start. Not seen in the second; cause not found (M-054). Arena prediction took up
  to 14 ms of one frame, frame work up to 16.1 of 16.7 ms (M-053).
- Here, on the merge: MSVC Release, no warnings; CTest 43/43; ASan 40/40; `hostile.mjs` passed;
  PCSX2 `network` passed all eight cases (co-op two, arena six), 0 late frames, worst frame work
  6.7 ms.
- Not run: the 30-minute runs again on the merge; two consoles; console; a real network or a
  second computer; a person playing; macOS; Linux.

### R-075 M-052 the late frame by phase, 2026-12-17

Claude worker `3534e6e..5145fc5` from `0bbc68c`; coordinator review; merged here.

- Cause, measured on the EE and the IOP: a printed line (`P2E render`) waited 18.9 ms in
  `fioWrite` for the music's seek-read (35.5 ms) on the IOP, which returned 0.2 ms before the
  write did. The reader at priority 40 kept the file server (96) off the processor; bracketing
  put the threshold between 96 (blocks) and 97 (does not).
- Fix: reader priority 120 (`650a398`). Base code late at music delays 0 and 100, not at 50 and
  200; fixed code passes at 0, 50, 100, 200 (3 runs each, identical because PCSX2 repeats
  exactly) and at 25, 75, 125, 150, 175, 300, 400 (disc run). A build without profiling showed the
  fault before and not after. Worker: MSVC no warnings, CTest 43/43, full suite 52/52 on
  `650a398`; its UTF-16 logs read here show only the deliberate failure cases.
- Here, on the merge: MSVC Release no warnings; CTest 43/43; `sectors.mjs` at delays 0 and 100
  passed (path, disc, damaged; disc loads 735 ms at most, no late frame). The suite was not run
  again: the merged code is the worker's code, and the records have changed since only.
- Not run: console, other ROMs' file server priority, a drive's real seek time, the IOP's other
  threads, the reader under a busy higher thread.

### R-076 M-055 match lifecycle, lobby and server configuration, 2026-12-17

Claude worker `ee98443..30bb116` from `3561cb6`; coordinator review; merged as `2d70ff0`.

- Built: server-owned lifecycle (`netmatch`: waiting, ready check, countdown, playing, results,
  next map), ready by an ordinary Start or Cross read from INPUT, rotation of up to eight maps,
  score and time limits, `--config` file (`srvconfig`, 4096 bytes, errors name the line), bounded
  server log (`serverlog.h`) with tick p50/p95/p99/worst, bandwidth and memory every `stats`
  seconds. WORLD_SNAPSHOT body prefix 16 to 18 bytes (match block); header stays 2.0; arena
  fingerprint `MERCURY-FPS-2`; largest datagram 1198 bytes. Second arena map, "Cooling Yard".
  Desktop, bot and PS2 clients follow scene changes and show the lifecycle. A Windows fault found
  by the worker: the log in text mode could pass its cap; now binary, covered by CTest `serverlog`.
- Review: no host setting, firewall or adapter change; no address committed (the one match in the
  added lines is a sample `192.168.1.10` in a parser test); no shell, command or script from the
  config (a plain log and pak path only); the log carries no addresses.
- Worker: MSVC Release no warnings; CTest 47/47; ASan on the net tests, and the ASan server with
  two ASan bots for 55 s (6 matches), no report; `hostile.mjs` PASS; `soak.mjs --minutes 5` PASS
  (both games, 13 stretches, 0 state mismatches). Short runs needed `--rejoin 6` and outages capped
  at 40% of a stretch; the 30-minute plan is unchanged.
- Here, on the merge: MSVC Release no warnings; CTest 47/47; ASan (Debug) 44/44; `hostile.mjs`
  with the ASan servers PASS (`build/tmp/m055-hostile/report.json`); PCSX2 `network.mjs` PASS
  coop, coop-turns, match, loss, four, restart, settings, lobby, adapter (`network-IOnlST`);
  `lobby` alone (`network-pf0aBf`): matches 1, 2, 3 on maps 1, 2, 1, 4,200 frames, 0 late, 2 scene
  loads of 50.05 ms, work avg 1.6 ms and worst 5.3 ms, heap 12,572 unchanged from first to last
  load, 7.5 KB/s down and 4.6 KB/s up; `arena.mjs` (the changed template) 0 late frames;
  EthEnable false afterwards. `suite.ps1` not run: only `runtime/net` and `runtime/ps2/net`
  changed under `runtime/`.
- Not run: a 30-minute lifecycle soak; the console's long run (`P2E_NETWORK_SOAK`) with the
  lifecycle; a real-UDP CTest of `--config`; console; a real network or a second computer; a
  person playing; macOS; Linux. Emulator results are not hardware results.

### R-077 M-057 server export and editor network playtest, 2026-12-18

Codex worker (gpt-6.2-sol, medium) `019b0d8..4d30532` from `a091264`; coordinator review; merged.

- Built: `p2cook export-server` (and the editor's export dialog) writes a dedicated-server package
  (server executable, PAK, commented `server.cfg`, README; arena and co-op profiles, a project
  without a network game is refused); a Play menu "Play with N clients" (2 to 4) that cooks, starts
  the server and N desktop clients as child processes owned by handle, shows the server's stats
  line, and stops exactly those processes; capped log capture. Racing is not covered (M-056 not
  merged when this was written).
- Review: no process killed by name (children by handle); no address in the added lines but the
  documentation address `192.0.2.2` in an export test; the website screenshot
  (`network-playtest.png`) shows four seated clients and no address.
- Worker: MSVC Release no warnings, CTest 49/49; host ASan 46/46 (GUI excluded); installed
  editor seated 2, 3 and 4 arena clients and 2 co-op clients.
- Here, on the merge: Release build without warnings (an out-of-memory linker error in a parallel
  build, while other workers were building, went away with one job); CTest 49/49.
- Not run: the export dialog's file picker, Linux, macOS, LAN clients, PCSX2, console; ASan on the merge.

### R-078 M-058 wall slides under rounding (Linux and macOS CI), 2026-12-18

Codex worker (gpt-6.2-sol, medium) `b2480c0..` from `9344387`; coordinator review; merged.

- Cause (WSL, GCC 15.2): a wall slide projects the motion onto the wall; at 45 degrees and near 30
  the projected inward remainder rounds to about -1.9e-9, so the same wall contact repeats on every
  recast, the pass cap discards the slide, and the walker stands still (grounded, feet 0). Seven
  angles perturbed by a few ULPs gave 11 failures. The exact angle that failed in the tag's CI was not
  reproduced (the original 17, 30 and 61 degrees passed in WSL with GCC 15.2).
- Fix: `runtime/common/src/fps.c` `slide` biases the horizontal projection outward by
  4 x FLT_EPSILON x (|x| + |z|); the sweep, radius and pass limit are unchanged. The same code
  runs on the PS2 (last bits of wall slides change). Regression: 45 degrees added to the loop in
  `test_collision.cpp`; red on the old source and green on the new in WSL; 175 perturbed angles pass.
- Worker: WSL Release 48/48; Windows Release 47/47, no warnings; collision under ASan; private PCSX2
  platformer (replay, roundtrip, restart, dense, transforms), arena and racing checks pass.
- Here, on the merge: Release build no warnings; CTest 49/49.
- Not run: macOS; the Linux CI itself on the fix (that is the next push); retail hardware.

### R-079 M-056 network racing, 2026-12-18

Claude worker `d51dac8..e7bd10a` from `fd63d84`; coordinator review; merged (one conflict, in
`tools/netplay/host.h` option parsing against M-057's co-op `--config`, resolved by keeping both).

- Built: RACE_SNAPSHOT (kind 10, header 2.0, fingerprint `MERCURY-RACE-1`, 18 + 48 x cars bytes, four
  cars 238), racing profile `runtime/net/src/netrace.c`, `netplay_racing_server` (+ `ai`, `grace`),
  bot, desktop client, PS2 race client, scene `online.p2scene`; the vehicle step is unchanged
  (additive calls in `runtime/common`). Contract C25, D-040.
- Review: no host settings, no address (documentation addresses only), no process killed by name.
- Worker: MSVC no warnings; CTest 48/48; ASan 45/45; hostile (Release and ASan) and a 5-minute
  soak with all three servers pass; PCSX2 race case: two 3-lap races against a desktop client, a bot
  and a computer car over 10% loss, 40 ms delay, 20 ms jitter, every car's place, laps and finish
  equal the server's, 11,768 frames, 0 late, worst frame 6.6 ms, worst replay frame 0.5 ms (13
  steps; budget 8 ms), heap and stack unchanged; single-player `racing.mjs` passes. The worker's one
  suite run (runtime/common changed) failed three steps under low host memory (network coop-turns,
  disc unreadable, skinning); each passed alone.
- Here, on the merge: Release build no warnings; CTest 50/50; PCSX2 `network.mjs` PASS coop,
  coop-turns, match, loss, four, restart, settings, lobby, adapter, race (`network-SJnQuo`);
  `hostile.mjs --game racing` PASS; EthEnable false afterwards.
- Not run: the full suite again on the merge (about an hour; do it before the next release, as
  `runtime/common` changed); ASan on the merge; a 30-minute race soak; console; a person playing;
  macOS and Linux for the racing tools. The cause of the one coop-turns failure under load is not
  found; it passed three times since (worker's rerun, here).

### R-080 Full emulator suite on the merge of M-055 to M-058, 2026-12-18

`tests/emulator/suite.ps1` on `mercury/integration` at `f494bd0` (M-056 network racing, M-057 and
M-058 merged), machine otherwise idle: **53 of 53 steps PASS** (includes network with all ten cases,
sectors, racing, disc, soak-short, skinning, animation, features); output
`runtime/ps2/build/suite-merge056`. The 53 UTF-16 logs scanned: only the deliberate failure cases
(diag damaged, disc retry and unreadable, enemy `failures=0`, sectors damaged sector). This clears the
three steps that failed under low host memory in M-056's own run (network coop-turns, disc
unreadable, skinning): they passed here. PCSX2 only; no console.

### R-081 M-059 racing in the server export and the editor playtest, 2026-12-18

Codex worker (gpt-6.2-sol, medium) `5e6157a..d9dcf06` from `b66d7c8`; coordinator review; merged
(`1ae5c6e`; the merged code is the worker's code, since integration had only record commits since its base).

- Built: `p2cook export-server` and the editor's export dialog package the racing server for a
  networked-race project (PAK, commented `server.cfg` with `ai`, `grace` and the lifecycle keys,
  README); Play with N clients starts the racing server and two to four racing clients; tests
  `racing_server_export` and `network_profile`; hosting docs and tutorial; website screenshot of four
  racing clients (read here: no address).
- Review: no process killed by name, no address added beyond documentation ones.
- Worker: MSVC Release no warnings, CTest 52/52; host ASan 49/49; the installed editor seated two,
  three and four racing clients.
- Here: the merged code built without warnings in a separate folder (`build-v`, editor off, because
  the M-053 worker's soak held the integration build's server binaries open) and CTest passed 49/49
  including `server_export`, `racing_server_export`, `network_profile`, `playtest_process`. The editor
  playtest itself and ASan were not repeated here.
- Not run: Linux, macOS, the export dialog's file picker, PCSX2 (nothing on the console changed), console.

### R-082 M-053 bounded prediction replay and M-054 evidence, 2026-12-18

Codex worker (gpt-6.2-sol, medium) `d1dae08..5195c0d` from `b66d7c8`; coordinator review; merged.

- M-053: the PS2 arena client reconciles once a frame after the receive drain, replays at most 24
  steps with a 4 ms deadline checked between steps, and above that shows the server's state and
  resumes prediction when a replay fits (`predict.budget`, `p2e_netarena_client_flush`). Paired
  30-minute PCSX2 runs (baseline vs candidate): peak reconciliation 7,812 to 4,227 us, total
  prediction 7,937 to 4,579 us, replay 75 to 24 steps a frame; 101,400 frames, 0 late, 141 state
  checks, 0 mismatches, all 13 stretches pass; work p50/p95/p99 1,500/3,020/4,160 us, peak frame work
  7.6 ms. Cost: 58 budget fallbacks and 44 in-life switches with a largest displacement of 1.7 world
  units; ordinary corrections 84 of 9,097 (baseline 0.115 to 0.130 mean, candidate about 0.133 units).
- M-054 evidence: the repeat of the baseline had a 47 s gap with a host USB reset (UASPStor 129,
  disk retries) around it; the candidate run had a host capture of 24,207 datagrams with no capture
  drops and every server-gone event followed a planned impairment. The original R-074 silence was
  **not reproduced**; the evidence supports no IOP or driver change.
- Worker: Release CTest 47/47 (editor off), ASan net tests 13/13, hostile traffic, 5-minute host
  soak, all ten PCSX2 cases.
- Here, on the merge: Release build no warnings; CTest 52/52; PCSX2 `network.mjs` all ten cases PASS
  (`network-AgYc58`); EthEnable false. Not run: the full suite (runtime changes are in `runtime/net`
  and `runtime/ps2/net` only), ASan on the merge, console, a person playing.

### R-083 Editor authoring tools M-060 to M-062, 2026-12-18
- Worker (Codex sol medium, report `tasks/M-060-progress.md`): MSVC Release without warnings, CTest
  54/54, targeted ASan checks, installed-editor captures (model inspector with clip preview, Arena
  collision and navigation overlay with a probe path, replication inspector for Arena and Racing with a
  live two-client playtest stats line), sample PAK output byte-identical to before.
- Here, on the merge `f63a6a9`: Release build 0 warnings; CTest 54/54 (195 s). I viewed the Racing
  replication screenshot: no address, no user path. Not run: PCSX2 (no runtime change), ASan on the
  merge, the full suite, a person using the panels, a console.

### R-084 Website manual, first round (M-063), 2026-12-18
- Worker (report `tasks/M-063-progress.md`): the manual grew from 21 to 55 pages with offline search
  and a site check in CI; seven template projects cooked and opened in Play; platformer ELF and ISO
  reached frame 120 in private PCSX2; ten targeted host tests.
- Here, on the merge `7607b84`: `python tools/website/build.py build/site` builds 55 pages;
  `tests/website_check.py` passes (55 pages, 596 search entries, 131 API identifiers). Not run:
  a person reading it. Most walkthrough pages are short (about 22 lines); a second round is deepening
  them. Not published (needs a push to `main`, which needs the user).

### R-085 Save schema 3 (M-064) and the second website round, 2026-12-18
- M-064 worker (Codex then Claude takeover, report `tasks/M-064-progress.md`): MSVC Release without
  warnings, CTest 54/54, ASan on the core tests (27 passed), one targeted PCSX2 cold-restart save
  (492-byte schema-3 copy, entities restored, first write 468.8 ms in the emulator). Not repeated after
  the last fixture edit; ASan not run on arena, rpg and racing; the Inspector and budget UI were not
  clicked through; no console.
- M-063 round 2 (Claude worker): 70 pages; `tests/website_check.py` passes (70 pages, 813 search
  entries, 131 API identifiers); scripting examples compile as one file with MSVC; many click-throughs
  were not run and say so on each page.
- Here, on the merge: Release build 0 warnings (a first build clashed with a second one I had started and failed to link `main.obj`; the rebuild alone passed); CTest 54/54; site build and check pass. Not run: the PCSX2 save check again (the setup needs the worker's D: junction and ninja path), ASan on the merge, a person, a console.


### R-086 Editor Hierarchy, Assets, and Scenes organization (M-065), 2026-12-19
- `1f80d1a` (Windows, MSVC Release, version `0.6.0`): Release build 0 warnings; full CTest 54/54
  passed (215.92 s), including new tests in `document` (`organization`), `core.document` (folder
  round-trip and cook), and `core.roundtrip` (`SceneFolder` and `Entity::folder`); `website_check.py`
  passed (70 pages, 813 search entries, 131 API identifiers).
- Headless editor screenshot captures (`mercury-engine.exe --screenshot ... --frames 5`, exit 0)
  inspected on a gameplay project with nested Hierarchy folders (`Environment`/`Gameplay`), `assets/`
  subfolders (`audio/`, `sprites/`), and `scenes/` subfolders (`scenes/chapter1/garden.p2scene`);
  `--show scenes` brings the new `Scenes` panel forward cleanly.
- Not run: ASan on this machine (covered by CI `sanitizers` job), Linux/macOS builds (covered by CI
  `desktop` matrix), PCSX2 (no PS2 runtime or PAK format changes), a person clicking interactively,
  a console.

### R-087 Persistent global HUD and batch asset import (M-066), 2026-12-19
- `8652150` + `c89f49e` (`#include <cstring>` for GCC/libstdc++; Windows, MSVC Release, version `0.6.1`): Release build 0 warnings; full CTest 54/54 passed (211.26 s on `8652150`, plus `document` rebuilt & passed 7.67 s on `c89f49e`), including `globalHudAndBatchImport` in `document` (verifying recursive folder
  import into `assets/` without duplicating glTF companion textures, global HUD merge across scenes
  without duplicating entities in `.p2scene` files, `P2E_SCREEN_SPACE` promotion, `showHud` opt-out
  with undo/redo, and `hudScene` update on `moveScene`) and `hudScene`/`showHud` in `core.roundtrip`;
  `website_check.py` passed (70 pages, 814 search entries, 131 API identifiers).
- Headless editor screenshot captures (`mercury-engine.exe --screenshot ... --frames 5`, exit 0)
  inspected on a temporary `platformer` project with `hudScene` set to `scenes/hud.p2scene`: both
  Scene view (`--show scenes`) and Game view (`--game`) render the global HUD text cleanly without
  duplicating the entity in `main.p2scene`, and `Scenes`, `Viewport` (`HUD` toggle), `Inspector`
  (`Show global HUD`), and `Assets` (`Import...`) reflect the controls. Temp project removed.
- Not run: ASan on this machine (covered by CI `sanitizers` job), Linux/macOS builds (covered by CI
  `desktop` matrix), PCSX2 (no PS2 runtime or PAK format changes; merged HUD uses existing runtime
  scene/sprite/text tables), interactive native file-dialog multi-select/drop click-through, a console.

### R-088 Runtime UI bindings, panel visibility, menu focus memory, and 256-var Save Schema 4 (M-067), 2026-12-20
- `e978468` (Windows, MSVC Release): Release build 0 warnings; full CTest 56/56 passed (210.29 s),
  including new `core.ui` (0.67 s; microbenchmark: 10k unchanged UI updates = 16 us, 10k changed
  updates = 67 us, `sizeof(P2eGame)` = 8,912 B, `world_arena` = 6,928 B) and `core.skills_hud`
  (0.07 s; end-to-end 14-skill RPG Global HUD sample using only `v0..v13`); `tests/website_check.py`
  passed (70 pages, 844 search entries, 158 API identifiers).
- Headless editor screenshots (`mercury-engine.exe --game --play --frames 15` and `--scene
  scenes/hud.p2scene --frames 5`, exit 0) inspected on `samples/skills_hud/project.p2proj`: live
  Play mode renders `SELECT:SKILLS  START:SAVE` and `MIN L2 XP 240` over the 3D dungeon room with
  `PAK 40 KiB`, `GS textures 16 / 1296 KiB`, `Worst-case save: 1060 / 10368 bytes per copy`.
- PS2Build (`ps2build build`, MIPS EE GCC `-Wall -Wextra -std=c99`): `runtime/ps2/build/bin/game.elf`
  built with 0 warnings (`2,728,264` bytes unstripped); staged `samples/skills_hud` built with 0
  warnings (`2,168,928` bytes unstripped).
- Private PCSX2 (slot 1, stopped afterwards):
  - `node tests/emulator/saves.mjs build/Release/p2cook.exe` -> `PASS saves, reload, recovery, browser files and card errors` (Schema 4 fresh save, cold reload, v1 288-byte migration, damaged copy recovery, card errors).
  - `node tests/emulator/saves.mjs build/Release/p2cook.exe snapshot` -> `PASS cold snapshot restore, 492 bytes, peak save/load service window 539661 us`.
- Not run: Linux/macOS builds and CI ASan (no push authorized yet), full PCSX2 `suite.ps1`, physical
  PlayStation 2 console (pending).

### R-089 Paragraph multi-line text and viewport snapping (M-068, release 0.6.2), 2026-12-20
- `d1f33b8` (Windows, MSVC Release, version `0.6.2`): Release build 0 warnings; full CTest 56/56
  passed (212.84 s), including multi-line bitmap paragraph rendering/wrapping/alignment/ink-bounds
  in `core.text`, `Text::multiline` round-trip in `core.roundtrip`, and `NewEntity::Paragraph` in
  `document`; `tests/website_check.py` passed (70 pages, 845 search entries, 158 API identifiers).
- PS2Build (`ps2build build`, MIPS EE GCC `-Wall -Wextra -std=c99`): `runtime/ps2/build/bin/game.elf`
  built with 0 warnings.
- Headless editor screenshot (`mercury-engine.exe --select StoryBox --screenshot ... --frames 5`,
  exit 0) inspected on a temporary `platformer` project with a multi-line centered `StoryBox`
  paragraph entity: renders 4 wrapped lines inside its ink bounding box, Inspector shows
  `Paragraph (multi-line)`, multiline text box, `Wrap width`, and `Alignment`, and Viewport toolbar
  shows `Snap` and `Grid...`.
- Not run: Linux/macOS builds and ASan locally (covered by CI on push/tag), physical PS2 console
  (pending).

### R-090 Runtime UI capacity expansion, O(1) hash table, and lifecycle APIs (M-069, release 0.6.3), 2026-12-20
- `5d4a434` (Windows, MSVC Release, version `0.6.3`): Release build 0 warnings; full CTest 56/56
  passed (182.02 s), including expanded `core.ui` (256 distinct bindings, index 255 / 257th overflow,
  first/middle/last/missing/invalid removal, freed slot reuse, 500x32 create/remove cycles, forced
  bucket-511/0 wrap-around hash-collision backward-shift deletion, automatic dot-prefix and explicit
  group clearing, 32 simultaneous bars + rebind + unbind + removed-key re-sync + hidden-bar draw
  skip, 16 independent focus groups + hide/reopen restore + disabled fallback + clear + scene
  transition Global HUD isolation, and unchanged `P2E_VARS = 256` / `P2E_SCRIPT_STATE_BYTES = 64`)
  and `core.skills_hud` (unmodified 14-skill RPG Global HUD sample passed in 0.09 s; `p2cook budget`
  reports `Scene arena 30 KiB of 512 KiB`).
- Microbenchmarks (`ctest -R "^core\.ui$" -V`):
  - `64` bindings: lookup `2.6 ns/op`, unchanged `2.7 ns/op`, changed `8.4 ns/op`
  - `128` bindings: lookup `2.0 ns/op`, unchanged `2.7 ns/op`, changed `8.4 ns/op`
  - `256` bindings: lookup `2.6 ns/op`, unchanged `3.0 ns/op`, changed `9.0 ns/op`
  - `32` bars x 1,000 updates: `1,149 us` (~`35.9 ns`/bar update); `16` focus groups x 1,000 updates:
    `4,286 us` (~`268 ns`/focus update)
  - Memory: `p2e_ui_memory()` = `23,968` B (was `5,584` B, `+18,384` B), `sizeof(P2eGame)` = `8,912` B
    (unchanged), `sizeof(P2eWorld)` = `1,744` B (unchanged).
- `tests/website_check.py`: passed (70 pages, 857 search entries, 169 API identifiers).
- PS2Build (`ps2build build`, MIPS EE GCC `-Wall -Wextra -std=c99`): `runtime/ps2/build/bin/game.elf`
  (32/32) and staged `samples/skills_hud` (53/53) both compiled and linked with 0 warnings.
- Not run: Linux/macOS builds and ASan locally (covered by CI on push/tag), PCSX2 runtime run for
  this patch (no GS/save/PAK format changes; existing PS2 EE binary built clean), physical PS2
  console (pending).

### R-091 Editor multi-selection and PS2Build stripped + unstripped ELF export (M-070, M-071, release 0.6.4), 2026-12-20
- `af9428e` (Windows, MSVC Release, version `0.6.4`): Release build 0 warnings; full CTest 56/56
  passed (193.73 s), plus rebuilt `mercury_editor` + `headless`/`document`/`ui` (3/3 passed after
  wrapping Inspector helper text), including new `multiSelectionBatchOps` (`duplicateMany`,
  `moveEntitiesToFolder`, `groupManyInEmpty`, `reparentMany`, `removeMany`, atomic undo/redo) and
  dual-ELF folder/ISO export + `findEeStrip` checks in `document`; `tests/website_check.py` passed
  (70 pages, 858 search entries, 169 API identifiers).
- Headless editor screenshot (`mercury-engine.exe ... --select Player,Pedestal --frames 5
  --screenshot ...`, exit 0) visually inspected on a fresh `firstperson` project: Hierarchy
  highlights both selected entities, Viewport draws the 3D group move gizmo at their centroid with
  bounds highlights on both entities, and Inspector displays `2 entities selected (2 top-level)`
  with 3D offset nudge and batch controls.
- Real PS2Build strip & `p2cook export` check:
  - `mips64r5900el-ps2-elf-strip.exe --strip-all` reduced `runtime/ps2/build/bin/game.elf` from
    `2,748,856` bytes to `661,360` bytes (76% smaller) while preserving `.p2e_pak` (`SHT_PROGBITS`,
    12 bytes) and `.shstrtab`.
  - `p2cook export ... --elf game.stripped.elf --unstripped game.elf` verified both ELFs with
    `verifyExportElf` and produced both `GAME.ELF` (`661,360` B) + `GAME_UNSTRIPPED.ELF`
    (`2,748,856` B) in folder export and `GAME.ELF;1` + `GAME_DBG.ELF;1` in ISO export (`4,659,200`
    bytes).
- Not run: Linux/macOS builds and ASan locally (covered by CI on push/tag), interactive mouse
  marquee/gizmo drag click-through, physical PS2 console (pending).

### R-092 Viewport click-through cycling, selection lock, and Inspector ID isolation (M-072, release 0.6.5), 2026-12-21
- `718e545` (Windows, MSVC Release, version `0.6.5`): Release build 0 warnings; full CTest 56/56
  passed (55/56 in initial run before fixing 1-frame mouse-activation setup in the new `ui` test,
  then `ui` rebuilt & passed 1/1 in 0.72 s), including `inspectorIdIsolation` in `tests/unit/test_ui.cpp`
  verifying that typing into Entity A's `InputTextMultiline` and switching directly to Entity B or C
  never overwrites the newly selected entity's text (both with and without `ClearActiveID`);
  `tests/website_check.py` passed (70 pages, 859 search entries, 169 API identifiers).
- Headless editor screenshots (`mercury-engine.exe samples/skills_hud/project.p2proj --scene
  scenes/hud.p2scene --select HudMining --frames 5 --screenshot ...`, exit 0) visually verified:
  Viewport toolbar displays `Lock` and `Sel: HudMining` cleanly beside `Grid...`, and Inspector
  renders the entity's scoped Text widget cleanly.
- Not run: Linux/macOS builds and ASan locally (covered by CI on push/tag), PS2 runtime unchanged
  (still built by CI `ps2` job), physical PS2 console (pending).

### R-093 Viewport drag performance fix and single-run release CI (M-073, release 0.6.6), 2026-12-21
- `a4e6a28` (Windows, MSVC Release, version `0.6.6`): Release build 0 warnings; full CTest 56/56
  passed (221.43 s); `tests/website_check.py` passed (70 pages, 860 search entries, 169 API
  identifiers).
- Headless editor 2D and 3D drag smoke checks (`mercury-engine.exe` on fresh `gameplay` 2D and
  `firstperson` 3D projects with `--drag`, `--undo`, `--save`, `--screenshot`): both exited 0 and
  produced `edit2d.png` (`472,689` bytes) and `edit3d.png` (`554,874` bytes).
- Verified `git ls-remote --tags origin 'refs/tags/v*'` matches annotated tag dereference
  (`refs/tags/v0.6.5^{}`) against commit SHA for the `.github/workflows/ci.yml` `gate` job.
- Not run: Linux/macOS builds and ASan locally (covered by single-run CI on atomic push/tag), PS2
  runtime unchanged (still built by CI `ps2` job), physical PS2 console (pending).
