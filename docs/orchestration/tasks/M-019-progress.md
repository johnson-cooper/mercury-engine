# M-019 independent review of M-018

Reviewed `fc51e0e332cd2676a64009a1ada35383eb39c686`. This worktree started
at `339f1b3`. `git diff --exit-code fc51e0e HEAD -- CMakeLists.txt
editor/CMakeLists.txt editor/package.cmake runtime/net runtime/ps2 tests/unit/net`
confirmed that the adapter, tests and build inputs inspected here match the
candidate. `git diff --check fc51e0e^ fc51e0e` passed.

## Findings

- **P2 — Windows sockets are inheritable.** [`udp.c:106`](../../../runtime/net/host/udp.c#L106)
  uses `socket()`, and configuration leaves handle inheritance enabled. A
  loopback-bound adapter socket returned `HANDLE_FLAG_INHERIT=1` from
  `GetHandleInformation`. A host process that starts a child with broad handle
  inheritance can pass along the socket and leave its bind alive after the
  owner closes it. The current UDP test is the only linked consumer. The
  editor's existing child launcher uses a handle allowlist. Create the Windows
  socket with `WSASocket` and `WSA_FLAG_NO_HANDLE_INHERIT` before introducing
  additional consumers.
- **P3 — POSIX close-on-exec is set after socket creation.**
  [`udp.c:57–60`](../../../runtime/net/host/udp.c#L57) sets `FD_CLOEXEC` with
  `fcntl`. A concurrent fork and exec elsewhere in the process can inherit the
  socket during the gap. Serializing operations on one `P2eUdpSocket` does
  not serialize process creation. Use atomic `SOCK_CLOEXEC` where supported.
  This is a source finding. The race was not exercised.

## Contract review

- Open publishes the native handle only after configuration and bind
  succeed. On Windows, each successful `WSAStartup` is balanced on failure
  or close, including version mismatch. The failure path closes any acquired
  handle and leaves the channel closed. POSIX accepts descriptor zero and
  closes the acquired descriptor on setup failure. Close clears the channel,
  so repeated closes are harmless under the documented single-owner contract.
- `FIONBIO` and `O_NONBLOCK` are set before the channel is published. Transfer
  errors map would-block, interruption and buffer pressure to retry, message
  size to `TOO_LARGE`, and the selected reset and route errors to `UNREACHABLE`.
  Other native failures become `ERROR`. Send rejects empty and oversized
  payloads up front and issues one `sendto` for each accepted payload. A short
  native send reports `ERROR`. The loopback test exercised an empty receive
  queue. Native send backpressure and ICMP mappings were reviewed in source.
- Address conversion copies the four IPv4 octets and converts only the port.
  `getsockname` returns the OS-assigned port, validates the family and address
  length, and writes `local` only on success. Loopback tests confirmed
  distinct ephemeral ports, returned source endpoints, duplicate bind failure
  and rebind after teardown. Wildcard bind was checked in source.
- The receive staging array is 1,201 bytes. The 1,201-byte input is rejected
  by the size check, and the 1,202-byte input exceeds the native receive buffer
  on both tested builds. Winsock's message-size error and the POSIX count
  capped at staging size both reach `TOO_LARGE`. Empty and oversized packets
  leave all outputs unchanged. A short caller buffer gets the required
  length, with peer and payload untouched, and the packet is consumed. Tests
  exercised all three discard cases, an exact 1,200-byte transfer and a
  final reply. Receive uses one native call and one bounded copy, with no
  heap allocation in the adapter. GCC reported 1,328 bytes of static stack
  usage for `p2e_udp_receive`. MSVC x64 Release disassembly showed a 1,312-byte
  stack allocation plus three 8-byte pushes. Neither reading includes callee
  frames.
- The generated host graph puts `p2e_udp_host`, `ws2_32` and `Threads::Threads`
  on the UDP test's dependency path, with no path from `p2e_runtime`,
  `p2cook`, or the headless tests. The editor target and package manifests and
  PS2Build source lists were checked in source. They exclude this adapter.
  The default desktop build still includes the standalone test. Offline
  executables and PS2 ELFs were not rebuilt for this review.

## Checks run

Native Windows MSVC 19.44, x64 Release. `$deps` below is the absolute path to
the integration worktree's already populated `build/_deps` directory. Build
and test outputs are under the review worktree.

```powershell
& 'C:/Program Files/CMake/bin/cmake.exe' -S . -B build/M-019/cmake -G 'Visual Studio 17 2022' -A x64 `
  -DP2E_BUILD_EDITOR=OFF -DFETCHCONTENT_FULLY_DISCONNECTED=ON `
  "-DFETCHCONTENT_SOURCE_DIR_JSON=$deps/json-src" "-DFETCHCONTENT_SOURCE_DIR_STB=$deps/stb-src" `
  "-DFETCHCONTENT_SOURCE_DIR_CGLTF=$deps/cgltf-src" --graphviz=build/M-019/cmake/targets.dot
& 'C:/Program Files/CMake/bin/cmake.exe' --build build/M-019/cmake --config Release --target p2e_udp_tests --parallel 1
& 'C:/Program Files/CMake/bin/ctest.exe' --test-dir build/M-019/cmake -C Release -R '^udp$' --output-on-failure
```

CTest passed 1/1 (0.03 s). `dumpbin /dependents` on the test exe confirmed its
`WS2_32.dll` import. `dumpbin /disasm` on `p2e_udp_host.lib` gave the Release
stack measurement. For the handle check, `link /DLL /EXPORT:p2e_udp_open
/EXPORT:p2e_udp_close` linked that same `.lib` with `ws2_32.lib` into
`build/M-019/msvc/udp-inspect.dll`. A Python `ctypes` call opened
`127.0.0.1:0`, queried the returned handle and closed the channel. It printed
`GetHandleInformation flags=0x1 HANDLE_FLAG_INHERIT=1` and verified that
close cleared the channel. The probe launched no child with handle inheritance.

POSIX branch on devkitPro MSYS2 GCC 15.3.0 (`x86_64-pc-cygwin`). Commands from
`build/M-019/msys2/` follow.

```powershell
gcc -std=c99 -O2 -Wall -Wextra -Werror -pedantic -fstack-usage -I../../../runtime/net/include -c ../../../runtime/net/host/udp.c -o udp.o
g++ -std=c++20 -O2 -Wall -Wextra -Werror -pedantic -pthread -I../../../runtime/net/include ../../../tests/unit/net/test_udp.cpp udp.o -o p2e_udp_tests.exe
.\p2e_udp_tests.exe
Get-Content udp.su
```

Both builds and the test exited zero. The test printed `PASS IPv4 UDP
loopback, endpoint and datagram bounds`. Native Linux and macOS remain
unverified. Neither run used WSL, PCSX2, external traffic or a full engine build.

The startup orchestration check reported that `WORKERS.md` lacked this worker
branch and worktree. The coordinator owns that shared record and the transport
follow-up. The review changes only this report.
