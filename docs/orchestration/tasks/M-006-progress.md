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

Next step is a dedicated host test target and CTest under MSVC AddressSanitizer,
including byte fixtures, rejection, window and loopback tests, seeded fuzzing
and offline source list verification. No other work in progress.
