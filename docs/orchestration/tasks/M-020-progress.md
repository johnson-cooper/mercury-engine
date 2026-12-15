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
