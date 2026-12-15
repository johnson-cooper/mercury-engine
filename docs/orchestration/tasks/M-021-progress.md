# M-021 independent handshake review

Reviewed `c464479536444fb84160e3aae2e228da7943ed3f..1f0b84c7fc5d569fa43ac303ae2287c3378e8adf`
against the Mercury 1.0 wire contract and M-020 brief. The review branch
started at `e9f07f730f4486923909855ecebbdd314b2cd520`. Builds used a Git archive
of the candidate under `build/m021/candidate/` so they exercised the exact
reviewed snapshot. This report is the only tracked change.

## Finding

**P2 — An ACK can change session state even when its newest receipt is past
the successfully sent sequence range.** `docs/NETWORK_PROTOCOL.md:28` defines
the ACK head as the newest received sequence in the opposite direction.
At `runtime/net/src/session.c:99–110`, the client checks whether any READY
it sent appears in the receipt. This permits a head outside its send
range. The candidate's `tests/unit/net/test_session.c:247–253` explicitly
expects establishment when the ACK head is 32 and the client has sent
only READY 0 and 1. The history bit names READY 0. The head cannot describe
a receipt from this handshake. At `runtime/net/src/session.c:228–232`, the
server consumes a fresh ACK_ONLY and refreshes idle time without comparing its receipt with
any successful server send. This also happens when the server has sent
zero datagrams in that direction because its first ACK send failed. The
client case is exercised by the passing candidate fixture. The server
case follows directly from the branch and was checked in source.

Validate the ACK head against the successfully emitted sequence range
before using the receipt to establish or extend a session. On the server,
cover a failed initial ACK send and an ACK_ONLY that refers to an unsent
sequence. Keep receive sequencing distinct from receipt validation when
READY carries an optional ACK. Replace the future-head acceptance fixture
with two checks, one that rejects the impossible head without changing
state and one that accepts a real send history after READY reordering.
Keep the bit-31 boundary in the receipt-window unit tests.

## Contract review

- The client starts in WAIT_WELCOME and accepts WELCOME or REJECT only
  after an accepted HELLO send, from the configured IPv4 address and
  port, for the outstanding nonce. WELCOME also checks the fingerprint
  and moves to WAIT_ACK. Subsequent WELCOMEs leave the phase, counters
  and clocks alone. The client's transition to ESTABLISHED requires a
  receipt of at least one successfully emitted READY, subject to the
  ACK-head finding above. Rejection and expiry stop transmissions.
- A matching HELLO creates a pending server slot. Content mismatch is
  rejected before allocation, and a different nonce on a live endpoint
  is rejected even if an earlier pool entry has expired. A repeat for
  the live endpoint and nonce reconstructs WELCOME with the same ID,
  slot and original tick and does not extend the deadline. READY checks
  the live endpoint and nonzero ID before touching the receive window.
  The first accepted READY establishes the slot even if the reply send
  fails. A later accepted READY can elicit an ACK without allocating
  another slot. ACK_ONLY does not generate a reply and cannot establish
  a pending slot. Role-inappropriate messages are dropped.
- Client send calls are capped at five per phase. On-time polls send at
  0, 250, 750, 1750 and 3750 ms, with a 5000 ms phase deadline. Failed
  sends count against the paced attempt limit and preserve the sequence
  number. The server increments its send sequence only after its
  callback accepts the full datagram. The caller supplies complete
  datagrams and serializes access to each session object.
- Pending slots expire at 10000 ms. Established peers expire after
  15000 ms without accepted input. Receive enforces deadlines before
  polling or sweeping has cleaned up state. A matching new HELLO may
  recycle an expired slot, with a fresh receive window and a nonzero ID
  that avoids occupied IDs across wrap. The unit tests exercised the
  exact pending and idle boundaries, ID collision at wrap, and stale
  READY after reassignment. Client elapsed-time arithmetic was tested
  across clock wrap.
- Unsupported versions, truncated frames and malformed fields fail in
  the existing codec before session mutation. The shared receive window
  leaves duplicate, stale and half-range ambiguous traffic unchanged.
  An older sequence within the 32-packet window is accepted once. The
  candidate tests cover lost WELCOME and ACK and callback backpressure.
  The independent check delayed READY 0 behind READY 1, reversed ACK
  arrival, and checked duplicate drops and the precise idle boundaries.
- Native host sizes were 72 bytes per client, 48 per slot and 784 per
  server including all 16 slots. The emitter uses a 52-byte local packet
  buffer. The ID search checks at most 17 candidates against at most
  16 occupied IDs. Client READY receipt matching scans at most five
  sequences. Source and object imports show no allocator or socket use.

## Checks run

All output is under the review worktree's `build/m021/`. From the worktree
root in PowerShell, extraction and strict GCC 15.3.0 checks used these
commands. `reorder.c` is the local in-process probe and reuses the candidate
test helpers. It lives with the build output.

```powershell
$review = Join-Path $PWD 'build/m021'
New-Item -ItemType Directory -Force "$review/candidate","$review/tmp" | Out-Null
git archive --format=tar --output="$review/candidate.tar" 1f0b84c
& "$env:SystemRoot/System32/tar.exe" -xf "$review/candidate.tar" -C "$review/candidate"
$env:TEMP = $env:TMP = "$review/tmp"
Set-Location "$review/candidate"
$strict = @('-std=c99','-O2','-Wall','-Wextra','-Werror','-Wpedantic','-Wconversion','-Wshadow','-Wstrict-prototypes','-Iruntime/net/include')
$net = @('runtime/net/src/codec.c','runtime/net/src/window.c','runtime/net/src/loopback.c')
gcc @strict @net tests/unit/net/test_net.c -o "$review/net.exe"
& "$review/net.exe"
gcc @strict @net runtime/net/src/session.c tests/unit/net/test_session.c -o "$review/session.exe"
& "$review/session.exe"
gcc @strict -c runtime/net/src/session.c -o "$review/session.o"
size "$review/session.o"
nm -u "$review/session.o"
gcc @strict @net runtime/net/src/session.c "$review/reorder.c" -o "$review/reorder.exe"
& "$review/reorder.exe"
```

Both suites and the reorder probe passed. The codec fuzz seed `0x6d657263`
gave 15,752 accepts and 84,248 rejects. GNU `size` measured 2916 bytes of
text and zero data or BSS. `nm -u` listed `p2e_net_acked`, `p2e_net_decode`,
`p2e_net_encode` and `p2e_net_record` only.

From the worktree root, CMake used MSVC 19.44.35228, native x64
RelWithDebInfo and cached dependency sources. The editor was enabled to
inspect its generated project. Only the two in-process test targets were
built. The initial configure warned that the source cache override for
TinyCC was missing. The test build and CTest passed. The command below
includes the cache override used on the follow-up run.

```powershell
$review = Join-Path $PWD 'build/m021'
$deps = (Resolve-Path ../ps2game-engine/build/_deps).Path
$env:TEMP = $env:TMP = "$review/tmp"
$cm = 'C:/Program Files/CMake/bin/cmake.exe'
$ct = 'C:/Program Files/CMake/bin/ctest.exe'
& $cm -S "$review/candidate" -B "$review/msvc" -G 'Visual Studio 17 2022' -A x64 `
  -DP2E_BUILD_EDITOR=ON -DP2E_ASAN=ON -DFETCHCONTENT_FULLY_DISCONNECTED=ON `
  "-DFETCHCONTENT_SOURCE_DIR_JSON=$deps/json-src" "-DFETCHCONTENT_SOURCE_DIR_CGLTF=$deps/cgltf-src" `
  "-DFETCHCONTENT_SOURCE_DIR_STB=$deps/stb-src" "-DFETCHCONTENT_SOURCE_DIR_SDL=$deps/sdl-src" `
  "-DFETCHCONTENT_SOURCE_DIR_IMGUI=$deps/imgui-src" "-DFETCHCONTENT_SOURCE_DIR_IMGUIZMO=$deps/imguizmo-src" `
  "-DFETCHCONTENT_SOURCE_DIR_TINYCC=$deps/tinycc-src" '-DCMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO=/debug /INCREMENTAL:NO'
& $cm --build "$review/msvc" --config RelWithDebInfo --target p2e_net_tests p2e_session_tests --parallel 1
$env:PATH = "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64;$env:PATH"
& $ct --test-dir "$review/msvc" -C RelWithDebInfo -R '^(net|session)$' -V --output-on-failure
dumpbin /dependents "$review/msvc/RelWithDebInfo/p2e_session_tests.exe" | Select-String 'asan|WS2_'
```

CTest passed 2/2 (`net`, `session`) with no AddressSanitizer findings.
`dumpbin` confirmed the AddressSanitizer runtime import. Configure, build
and test logs are `build/m021/msvc-*-final.log`.
Generated Visual Studio projects put `session.c` only in
`p2e_session_tests.vcxproj`. Inspection of project references and source
and library entries found no network dependency in the runtime, cooker,
headless tests, or editor and its linked targets. The PS2Build source
lists exclude `runtime/net/`. This is build configuration and source
evidence for offline isolation.

`git diff --check c464479..1f0b84c` passed. The candidate source check had no
matches for network calls, headers or paths in `runtime/common`,
`runtime/ps2`, `runtime/scripts`, `editor` or `tools/asset_cooker`.

```powershell
git grep -n -E 'p2e_net_|p2e/(session|net|loopback)\.h|runtime/net' 1f0b84c -- runtime/common runtime/ps2 runtime/scripts editor tools/asset_cooker
git grep -n -E 'p2e_udp_host|p2e_session_tests|net/src/session\.c' 1f0b84c -- '*CMakeLists.txt' '*.yaml'
```

The review used in-process traffic on Windows. No full build, socket test,
WSL, PCSX2, public traffic or PS2 hardware run was part of this review.
The startup orchestration checker flagged the review branch and worktree
missing from `WORKERS.md`. The coordinator owns that shared record.
