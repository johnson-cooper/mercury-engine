# M-030 progress

Started on dispatch head `4360850`, above integration `7aaee66`. Startup
`node tools/orchestration/check.mjs` reports only the missing worker branch and
worktree entries in shared records. Integration owns those records.

Next, expose the validated snapshot ACK, measure its age in client simulation
ticks, and build the constant/variable delay fixtures. Build and test output
will be under `%TEMP%/mercury-M030-release` and `/tmp/mercury-M030-asan` in WSL.

Implemented the bounded tick estimator, kept the packet and server behavior
intact, and wired the netplay client through it. The in-process fixture passes
every constant delay from 0 through 800 ms RTT and both delay steps. The
low-delay impaired fixture matches the fixed-lead counters.

Strict GCC C99 passes. The first full MSVC Release CTest passed 28/28. MSBuild
warned about intermediate files under the OS temp directory (MSB8029), so the
final clean Release build will use `E:/orca/mercury-M030-release`. The WSL
ASan run is at `/tmp/mercury-M030-asan`. Next, finish both and record evidence.

## Results for implementation `cae7fcb`

- Uses the ACK head supplied with a session-validated, game-accepted snapshot.
  Records only successful INPUT sends in a 64-entry sequence-indexed ring.
  Each matched ACK retires that entry and older ones. The estimator uses the
  minimum of the latest eight samples to suppress transient ACK delay.
- Targets six ticks ahead of a newly accepted snapshot during startup and
  at low RTT, and measured RTT plus two ticks once RTT exceeds six ticks.
  The target is bounded to 6-50 ticks with a 48-tick measured RTT ceiling.
  The command tick can continue through ordinary snapshot phase changes
  within ten ticks of the target. A resync in either direction discards
  redundant samples so they keep their original tick assignments.
- Tests sweep 25 fixed one-way settings (0-24 ticks each way), including
  500 ms RTT and the 800 ms ceiling. Each slot applied 200/200 of its own
  commands at each setting after 120 ticks of settling from the first
  snapshots for both peers. The zero-delay path measures one tick from
  the fixture's snapshot publication order. Both slots also applied
  200/200 after 120 ticks following each step from 2 to 48 and back to
  2 RTT ticks, with no early drops in the measurement intervals.
- The 60-tick RTT case saturates the estimator and increments
  `rtt_limited`; the server counts old samples and applies zero commands
  per slot. Inputs whose packet sends have aged out of the ring produce
  no RTT sample. Server old and early counters remain available even then.
- Seed 1234 with 10% loss, 5% duplication and up to three extra delay ticks
  applied 589 and 586 commands, with 1 and 4 repeats and zero neutral ticks,
  exactly matching the fixed-lead comparison. Two runs with that seed
  produced the same trace, including with different prefill bytes.
- MSVC x64 sizes changed from 72+4224 to 88+4504 for the session and game
  objects, respectively. That is 296 additional caller-owned bytes per
  client, including alignment. The server sizes, wire format, simulation,
  32-tick queue window and D-019 repeat rule are unchanged.
- Configuring both host builds passed CMake's offline source/link dependency
  guard. Changes are confined to the optional network module, its netplay
  client and its tests. Hardware and emulator validation were outside this
  dispatch.

Strict C99 passed with Ubuntu GCC 15.2.0 in WSL, using the following command
for each of the five portable C files and the POSIX UDP adapter.

```sh
gcc -std=c99 -pedantic -Wall -Wextra -Werror -Iruntime/net/include -Iruntime/common/include -fsyntax-only "$file"
```

The WSL sanitizer configuration used Ninja, GCC 15.2.0, Debug,
`-DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF` and the pinned JSON, stb and cgltf
source trees from the integration workspace.

```sh
cmake -S . -B /tmp/mercury-M030-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF
cmake --build /tmp/mercury-M030-asan -j 4 --target p2e_net_tests p2e_session_tests p2e_udp_tests p2e_netgame_tests netplay_server netplay_client
ctest --test-dir /tmp/mercury-M030-asan -R '^(net|session|udp|netgame|netplay)$' --output-on-failure
```

The final WSL build and sanitizer CTest passed all five tests (net, session,
UDP, netgame and real loopback netplay) in 11.23 seconds with
AddressSanitizer and UndefinedBehaviorSanitizer enabled. Logs are in
`/tmp/mercury-M030-asan`.

Windows MSVC 19.44.35228.0 x64 Release built with zero warnings with the
editor enabled. The following commands used the pinned local FetchContent
trees for JSON, stb, cgltf, SDL, ImGui, ImGuizmo and TinyCC via the
`FETCHCONTENT_SOURCE_DIR_*` cache variables.

```powershell
cmake -S . -B E:/orca/mercury-M030-release -G 'Visual Studio 17 2022' -A x64
cmake --build E:/orca/mercury-M030-release --config Release --parallel 6
ctest --test-dir E:/orca/mercury-M030-release -C Release --output-on-failure
& E:/orca/mercury-M030-release/Release/p2e_netgame_tests.exe
```

Full CTest passed 28/28 in 17.06 seconds, including real UDP loopback netplay.
The generated offline project files for p2e_runtime, p2e_cooker, p2cook,
p2e_document and mercury_editor also contained zero network source paths or
network library references. Logs are in `E:/orca/mercury-M030-release`.

Next, integration can review and merge `cae7fcb` and this report. The worker
branch's orchestration check still flags its missing WORKERS entries and the
pending integration code-sync update. Those are coordinator-owned records.
