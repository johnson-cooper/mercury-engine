# M-020 bounded session handshake

Started clean at brief commit `c464479536444fb84160e3aae2e228da7943ed3f` on
`johnson-cooper/mercury-net-session`. The startup check flagged this new branch
and worktree in the base snapshot. The coordinator has already listed both in
`mercury/integration`. No worker edits to shared records.

## Session implementation

Added `runtime/net/include/p2e/session.h` and `runtime/net/src/session.c`. The
single caller supplies an opaque content fingerprint, fresh nonzero client
nonce, monotonic milliseconds and nonblocking send callback. Only a successful
send consumes a sequence number. Until a READY has been sent, an ACK for zero
has no effect. Per phase the client tries at most five sends, normally at
0, 250, 750, 1750 and 3750 ms, with a 5000 ms deadline. No catch-up bursts.
Server slots expire after 10000 ms pending or 15000 ms idle. A new nonce on
a live endpoint receives capacity unavailable. Cached WELCOME fields include
the original tick. A duplicate HELLO does not refresh timers. The caller
sweeps slots and polls the client even in the absence of traffic.

PowerShell at worktree root with MSYS2 GCC 15.3.0 on Windows

```powershell
New-Item -Type Directory -Force build/tmp | Out-Null
$env:TEMP = $env:TMP = "$PWD\build\tmp"
gcc -std=c99 -O2 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Iruntime/net/include runtime/net/src/codec.c runtime/net/src/window.c runtime/net/src/loopback.c tests/unit/net/test_net.c -o build/net.exe
./build/net.exe
gcc -std=c99 -O2 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Iruntime/net/include -c runtime/net/src/session.c -o build/session.o
size build/session.o
nm -u build/session.o
```

The pre-change codec and loopback baseline passed (15752 fuzz accepts and
84248 rejects). The session object compiled without diagnostics. GNU size
reported 2788 bytes text, zero data and BSS. Undefined symbols were only
`p2e_net_acked`, `p2e_net_decode`, `p2e_net_encode` and `p2e_net_record`.

Next add focused host tests and CMake wiring, then run strict C99 and MSVC
AddressSanitizer checks in `build/`. No uncommitted implementation at this step.

## Host tests and final slot initialization

Runtime commit `49e867e` followed by a change to construct the pending slot
before replacing an expired one, preserving a peer argument that points at
the old slot. Added `tests/unit/net/test_session.c` and the standalone
`p2e_session_tests` target in `CMakeLists.txt`.

The in-process tests route encoded packets through the existing queue and
check normal connection, dropped WELCOME and ACK, failed sends in both
directions, exact retry times, expiry before polling, clock wrap, cached
WELCOME bytes, duplicate input, delayed ACK history, stale and half-range
sequences, reordered sequence at age 32, invalid versions, truncation, wrong
direction, endpoint, nonce, content and session, and no ACK loop. They compare
state byte for byte on drops and server rejections. The pool tests cover
invalid configuration, all 16 slots, a conflicting nonce, an expired hole
before a live slot, ID wrap and collision, and old READY after reassignment.

Additional commands from the worktree root, with TEMP and TMP as above.
Dependency sources are read from the existing sibling build cache.

```powershell
gcc -std=c99 -O2 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Iruntime/net/include -c runtime/net/src/session.c -o build/session.o
size build/session.o
nm -u build/session.o
gcc -std=c99 -O2 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Iruntime/net/include runtime/net/src/codec.c runtime/net/src/window.c runtime/net/src/loopback.c runtime/net/src/session.c tests/unit/net/test_session.c -o build/session.exe
./build/session.exe
$deps = (Resolve-Path ../ps2game-engine/build/_deps).Path
& 'C:/Program Files/CMake/bin/cmake.exe' -S . -B build -DP2E_BUILD_EDITOR=OFF -DP2E_ASAN=ON "-DFETCHCONTENT_SOURCE_DIR_JSON=$deps/json-src" "-DFETCHCONTENT_SOURCE_DIR_CGLTF=$deps/cgltf-src" "-DFETCHCONTENT_SOURCE_DIR_STB=$deps/stb-src" '-DCMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO=/debug /INCREMENTAL:NO'
& 'C:/Program Files/CMake/bin/cmake.exe' --build build --config RelWithDebInfo --target p2e_net_tests p2e_session_tests --parallel 1
$env:PATH = "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64;$env:PATH"
& 'C:/Program Files/CMake/bin/ctest.exe' --test-dir build -C RelWithDebInfo -R '^(net|session)$' -V --output-on-failure
git grep -n -E 'p2e_net_|p2e/(session|net|loopback)\.h|runtime/net' -- runtime/common runtime/ps2 runtime/scripts editor tools/asset_cooker
Get-ChildItem build/*.vcxproj | Select-String -Pattern 'net[\\/]src[\\/]session.c|p2e_session_tests.vcxproj' | Select-Object Filename,Line -Unique | Format-Table -AutoSize -Wrap
```

MSYS2 GCC 15.3.0 strict build and tests passed. Final host object text is
2916 bytes, data and BSS zero, with the same four undefined symbols. GCC and
MSVC x64 agree on 72 bytes per client, 48 per slot, and 784 per server with
all 16 slots. MSVC 19.44.35228 RelWithDebInfo built without diagnostics.
CTest passed 2/2 (`net`, `session`) with no AddressSanitizer findings. Log in
`build/Testing/Temporary/LastTest.log`. The offline source grep returned no
matches. Generated projects show only the session test compiling session.c,
with ALL_BUILD referencing that test. No runtime or editor link changes.

No uncommitted implementation remains after this step. Next verify the
committed diff and record final handoff. This work covers in-process handshake
state only. The caller must supply a compatible fingerprint and handle
transport, truncation and pacing of inbound requests. No public authentication,
game messages, full build, WSL, emulator or console test. Hardware pending.

## Handoff

Code and tests at `192d75d` on top of `49e867e`. `git diff --check c464479 HEAD`
passed and `git status -sb` showed a clean task branch. The worker snapshot's
`node tools/orchestration/check.mjs` exited 1 for the base WORKERS.md entries
and STATUS.md still pointing to `027500b`. The coordinator owns both records.
Ready for independent review and integration checks. No uncommitted work.

## M-021 follow-up

Resumed from clean `1f0b84c` for the P2 finding in review `e55b71e`.
The new directed assertions failed on the original client, then on the
original server after the client fix. A history bit for READY 0 no longer
allows a receipt headed by 32 when only READY 0 and 1 went out. The client
checks the head directly against its successful contiguous sends. Both
ACK_ONLY and READY with ACK_VALID now require a head the server could have
sent before any receive window or deadline change. READY without ACK_VALID
still works, including after a failed initial ACK send.

A per-slot flag distinguishes the first sequence cycle from later cycles.
Before wrap the head must be below the next sequence. Modular age from
the latest successful send must also be less than half the sequence space.
This admits delayed pre-wrap receipts after wrap while excluding future
and ambiguous heads. The test seeds the server counter near wrap and then
exercises actual sends across the boundary. Another test reverses READY
and ACK delivery and accepts both receipts after a third READY. Drop
helpers compare the whole state and check for unwanted server replies.

Reran from this worktree root using the existing MSVC AddressSanitizer
configuration and the same strict GCC options.

```powershell
$env:TEMP = $env:TMP = "$PWD\build\tmp"
gcc -std=c99 -O2 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Iruntime/net/include runtime/net/src/codec.c runtime/net/src/window.c runtime/net/src/loopback.c tests/unit/net/test_net.c -o build/net.exe
if ($LASTEXITCODE) {exit $LASTEXITCODE}
./build/net.exe
if ($LASTEXITCODE) {exit $LASTEXITCODE}
gcc -std=c99 -O2 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Iruntime/net/include runtime/net/src/codec.c runtime/net/src/window.c runtime/net/src/loopback.c runtime/net/src/session.c tests/unit/net/test_session.c -o build/session.exe
if ($LASTEXITCODE) {exit $LASTEXITCODE}
./build/session.exe
if ($LASTEXITCODE) {exit $LASTEXITCODE}
gcc -std=c99 -O2 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Iruntime/net/include -c runtime/net/src/session.c -o build/session.o
if ($LASTEXITCODE) {exit $LASTEXITCODE}
size build/session.o
nm -u build/session.o
$env:TEMP = $env:TMP = "$PWD\build\tmp"
& 'C:/Program Files/CMake/bin/cmake.exe' --build build --config RelWithDebInfo --target p2e_net_tests p2e_session_tests --parallel 1
if ($LASTEXITCODE) {exit $LASTEXITCODE}
$env:PATH = "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64;$env:PATH"
& 'C:/Program Files/CMake/bin/ctest.exe' --test-dir build -C RelWithDebInfo -R '^(net|session)$' -V --output-on-failure
if ($LASTEXITCODE) {exit $LASTEXITCODE}
dumpbin /dependents build/RelWithDebInfo/p2e_session_tests.exe | Select-String 'asan|WS2_'
```

GCC 15.3.0 passed both suites, including the same 15752 accepted and
84248 rejected codec fixtures. The session object remains 2916 bytes text
and zero data or BSS. It imports only decode, encode and record. Client,
slot and server sizes remain 72, 48 and 784 bytes respectively. MSVC
RelWithDebInfo CTest passed 2/2 with no sanitizer findings and dumpbin
confirmed the ASan runtime import. No socket, full build, PCSX2 or console
run. The startup records check still flags coordinator-owned WORKERS.md
and STATUS.md in this snapshot. No uncommitted work after this step.
Next the coordinator can review and integrate the corrected candidate.
