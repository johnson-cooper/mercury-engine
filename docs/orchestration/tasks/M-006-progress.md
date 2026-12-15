# M-006 worker progress

Started clean at `fe8093358f6ff68e1c39b8cefae72430027f6704` on
`johnson-cooper/mercury-net-codec`. This commit introduced the brief.
`node tools/orchestration/check.mjs` reported the new branch and worktree absent
from this snapshot's WORKERS.md. Shared records belong to the coordinator.

## Runtime

Added the C99 codec, modular receipt window and ACK lookup, and in-process queues
under `runtime/net/{include/p2e,src}`. Each caller supplies zero-initialized state.
Encoding checks the fields and capacity before writing. Decoding checks lengths
before any body access and only publishes a fully validated packet. The two
independent single-threaded FIFOs each hold eight datagrams of 1–1200 bytes.
They copy opaque bytes so the codec can also be tested with malformed packets.
No heap, global pools, socket calls, platform headers or offline dependencies.

From the worktree root, PowerShell, GCC 15.3.0 on Windows MSYS2, compiled all
three objects without diagnostics. GNU size reported zero data and BSS for each.

```powershell
$env:TEMP = $env:TMP = "$PWD\build\tmp"
New-Item -ItemType Directory -Force $env:TEMP
Push-Location build
gcc -std=c99 -Wall -Wextra -Wpedantic -Wconversion -Werror -I../runtime/net/include -c ../runtime/net/src/codec.c ../runtime/net/src/window.c ../runtime/net/src/loopback.c
size codec.o window.o loopback.o
Pop-Location
```

## Host verification

Runtime commit `0b0cd4a`. Added `tests/unit/net/test_net.c` and the independent
`p2e_net_tests` target in the root CMakeLists.txt. Ran from this worktree in
PowerShell with TEMP and TMP as above. Existing dependency sources were read
from the sibling build cache. All generated output is in this worktree's build/.

```powershell
$deps = (Resolve-Path ../ps2game-engine/build/_deps).Path
& 'C:/Program Files/CMake/bin/cmake.exe' -S . -B build -DP2E_BUILD_EDITOR=OFF -DP2E_ASAN=ON "-DFETCHCONTENT_SOURCE_DIR_JSON=$deps/json-src" "-DFETCHCONTENT_SOURCE_DIR_CGLTF=$deps/cgltf-src" "-DFETCHCONTENT_SOURCE_DIR_STB=$deps/stb-src"
& 'C:/Program Files/CMake/bin/cmake.exe' -S . -B build '-DCMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO=/debug /INCREMENTAL:NO'
& 'C:/Program Files/CMake/bin/cmake.exe' --build build --config RelWithDebInfo --target p2e_net_tests --parallel 1; if ($LASTEXITCODE) { exit $LASTEXITCODE }; $env:PATH = "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64;$env:PATH"
& 'C:/Program Files/CMake/bin/ctest.exe' --test-dir build -C RelWithDebInfo -R '^net$' -V --output-on-failure
gcc -std=c99 -Wall -Wextra -Wpedantic -Wconversion -Werror -Iruntime/net/include -O2 runtime/net/src/codec.c runtime/net/src/window.c runtime/net/src/loopback.c tests/unit/net/test_net.c -o build/net_gcc.exe
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& ./build/net_gcc.exe
```

- MSVC 19.44.35228 x64, CMake 4.4.0-rc2, AddressSanitizer. Final RelWithDebInfo
  build had no diagnostics. CTest `net` passed 1/1 with no ASan findings. Log
  in `build/Testing/Temporary/LastTest.log`. Earlier runs passed too. With the
  first configuration alone, Release emitted C5072 and LNK4302 for missing
  debug info and RelWithDebInfo emitted LNK4300 for incremental linking. The
  second configure command disables incremental linking in this build cache.
- GCC 15.3.0 strict C99 optimized build passed without warnings and the binary
  exited 0. Both compilers measured packet 48 bytes, window 12, queue 9,618
  (9,600 payload + 16 length + 2 indices), complete loopback 19,236. These
  are host object sizes. There is no preallocated network state outside the
  caller's objects.
- Covered exact bytes of all five messages, unaligned decode/encode, every
  truncated prefix and short output capacity, malformed fields, unchanged
  failed outputs, ACK zero, wrap, all 32 ages, stale/duplicate/ambiguous input,
  advances of 31/32/33 and half-range boundaries. Also tested HELLO → WELCOME
  → READY → ACK_ONLY, READY with ACK, REJECT, maximum payload, three FIFO
  wraps, independent directions, full and short-buffer retries.
- Both builds with xorshift32 seed `0x6d657263` parsed 25,000 random buffers
  and 75,000 mutated fixtures. 15,752 accepted and re-encoded byte for byte,
  84,248 rejected. This is a deterministic regression test, not exhaustive.

## Offline checks

```powershell
Select-String -Path runtime/ps2/ps2.yaml,runtime/ps2/staged.yaml,runtime/ps2/diag.yaml -Pattern 'sources:|include_dirs:|libs:'
Select-String -Path editor/app/build.cpp -Pattern 'stageSources\(|stageFile\(|staged.yaml'
Select-String -Path tools/asset_cooker/staging.cpp -Pattern 'ps2/|sources:|libs:'
Get-ChildItem build/*.vcxproj | Select-String -Pattern 'runtime[\\/]net[\\/]|p2e_net_tests.vcxproj' | Select-Object Filename,Line -Unique | Format-Table -AutoSize -Wrap
git grep -n -E 'p2e_net_|p2e/(net|loopback)\.h' -- runtime/common runtime/ps2 runtime/scripts editor tools
```

Direct, staged and diagnostic PS2Build source lists and libraries omit net.
The editor stages common headers/sources, ps2 and scripts. Feature substitution
adds no network files. The generated host projects show only the network test
compiling these sources. ALL_BUILD references the test as a build target.
The final grep found no includes or calls (exit 1).

## Handoff

Tests and CMake commit `bd918bc`. `git diff --check fe80933 HEAD` passed and
`git status --short --branch` showed a clean branch. The final worker-side
`node tools/orchestration/check.mjs` exited 1 for coordinator-owned records.
This snapshot lacks the net-codec and pak6 branches/worktrees in WORKERS.md
and STATUS.md predates both M-006 code commits.

No uncommitted implementation remains. Next step is coordinator review and
integration regression testing. This worker ran only focused host tests and
static export checks. No full suite, PS2 build, emulator or hardware run.
Session and endpoint policy, real sockets, game traffic, thread synchronization
and console memory measurements are outside this task.

## M-016 review follow-up

Addressed both test coverage findings from `27bc2b7`. The ACK_ONLY fixture
checks the exact bytes `78 56 34 12 01 00 00 80` for newest
`0x12345678` and history `0x80000001`. It decodes the independent golden
bytes and queries the ACK at ages 1, 2 and 32. The loopback exchange still
tests an ACK of sequence zero. Both the WELCOME encoder and decoder reject
simulation at 29 Hz with snapshot at 30 Hz, with output preserved on failure.

Reran the focused AddressSanitizer build and test from the worktree root
using the existing `P2E_ASAN=ON` CMake cache.

```powershell
$env:TEMP = $env:TMP = "$PWD\build\tmp"
& 'C:/Program Files/CMake/bin/cmake.exe' --build build --config RelWithDebInfo --target p2e_net_tests --parallel 1
$env:PATH = "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64;$env:PATH"
& 'C:/Program Files/CMake/bin/ctest.exe' --test-dir build -C RelWithDebInfo -R '^net$' -V --output-on-failure
```

Build completed without diagnostics. CTest passed 1/1 with no ASan findings.
Seed `0x6d657263` produced 15,752 accepts and 84,248 rejects. Log:
`build/Testing/Temporary/LastTest.log`. Ready for coordinator integration.
