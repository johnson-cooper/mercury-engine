# M-051 Network stress and impairment: report

Worker `claude-sonnet-5-5`, effort high. Base `fbd5267`. 2026-12-17. **Nothing here is proven on
hardware**, on a second computer or with people. All runs used one computer; the console runs
used this worktree's private PCSX2.

## State

Finished. Nothing uncommitted. No process left running; the private instance is stopped and its
ini is as `setup` left it (`EthEnable=false`). `build-asan` is removed. Outputs kept under
`build/`: `soak30`, `hostile`, `hostile-asan`, `ps2-results`, `ps2-*.log`.

## Faults

1. **Fixed.** HELLOs with the right fingerprint from as many ports as there were seats held every
   seat for 10 s, so an honest client was refused for as long as they came. `session.c`: once
   unheld seats are all reserved, a further HELLO gets a WELCOME the server keeps nothing for,
   and its READY takes the seat. `test_half_open` in `test_session.c` failed before the fix
   (`decode(welcome).kind == P2E_NET_WELCOME`) and passes. `P2eNetServer` gained `secret` and
   `next_offer`; the struct is 1,056 bytes.
2. **Open, cause not found.** In the first 30-minute PS2 arena run the console twice received
   nothing for about 5 to 11 s on a clean network (once in `server-restart`, once in `lossy`,
   where 25% loss does not explain 3 s of silence). It showed `server-gone`, pressed Start and
   was back after `rejected-full` for the seat timeout. What was tried: the PCSX2 log shows
   dozens of datagrams for the console's abandoned port arriving in the same second when the
   silence ended, so they had been queued on the receive side; the server still held the seat
   when the console retried, so the console's own datagrams had been arriving. That the queue is
   below `lwip_recvfrom` (emulated adapter, SDK `smap`/`netman` or EE lwIP) is an inference, not
   a measurement. `server_gone` in the report now records what the relay passed to the console
   before each such state. A second 30-minute arena run had none (all seven matched planned
   silences or stopped servers); the co-op run's and the desktop runs' states showed none. The
   client's state is worked out every frame, so one left alone returns to playing by itself if
   datagrams resume while the seat is held.

## Limits found and left

- No authentication (by design): a forger with a player's address, port and session can stop that
  player being heard until the seat is freed and they join again; a stranger who completes the
  handshake holds a seat.
- Two clients offered the same stateless seat: the second is not answered and tries again. Only
  when more ask at once than seats are free.
- The arena client's reconcile replays up to 64 commands in one frame. Worst frame work in the
  two arena runs was 13.7 and 16.1 ms of 16.7 (prediction alone 11.6 and 14.0 ms). No frame was
  late. A level with more to collide with, or a console, could miss one. Worth a task of its own.
- A silence longer than the seat timeout (arena 15 s, party 5 s) needs Start on the console;
  the desktop clients do not reconnect and must be restarted.
- A flood that fills the socket's buffers loses honest datagrams too.

## Actual results

| Run | Result |
|---|---|
| Desktop 30 min, both games at once (`soak.mjs`, 13 stretches) | PASS; 1,225 arena and 602 co-op checkpoints, 0 differing; no deaths |
| Hostile, MSVC Release (`hostile.mjs`, 4,000/s) | PASS; 544,680 arena and 510,200 co-op datagrams sent; honest join 239 and 306 ms |
| Hostile, address-sanitizer servers | PASS; 581,720 and 545,640; no sanitizer report |
| PS2 co-op 30 min | PASS; 102,000 frames, 0 late, 63 loads of one frame, 156 checkpoints, 0 differing |
| PS2 arena 30 min, twice | PASS; 99,000 and 102,000 frames, 0 late, 151 and 157 checkpoints, 0 differing |
| `network.mjs` ordinary checks (both games) | PASS |
| MSVC Release build | exit 0, no warnings |
| CTest, Release | 43/43 |
| CTest, address sanitizer, no editor | 40/40 (C5072/LNK4302 only: the tree's ASan setting has no debug information) |

The PS2 builds had no warnings. Tick time, frame work percentiles, bandwidth and server process
memory: `docs/BENCHMARKS.md`. Console memory: `docs/MEMORY_BUDGETS.md`. Heap, main stack, scene
memory, IOP free and server private bytes did not grow.

`suite.ps1` was not run: the only shared runtime change is in `runtime/net`.

## Commands

```powershell
cmake -S . -B build; cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release
node tools/netplay/soak.mjs --build build --out build/soak30
node tools/netplay/hostile.mjs --build build --out build/hostile
cmake -S . -B build-asan -DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF
cmake --build build-asan --config Release
ctest --test-dir build-asan -C Release      # sanitizer DLL folder on PATH
node tools/netplay/hostile.mjs --build build --servers build-asan --out build/hostile-asan
$env:P2E_NETWORK_SOAK=30; $env:P2E_NETWORK_ONLY='coop'   # then 'arena'
node tests/emulator/network.mjs <p2cook> <arena server> <arena desktop> <rpg server> <rpg desktop>
```

## Commits

`1607982` HELLO fix and server output, `992b579` scripted client, `06bb995` relay and long
session, `6fa7dce` hostile script, console long run and protocol text, `c9e63b6`, `1207584`,
`232c95d`, `f25e2b5`, and the commit of this report.

## Contract text to add (contracts not edited)

C14, after "Input, timing lead, sessions, repeat and neutral rules are those of the two-actor
game.":

> **Seats and handshakes (M-051).** A HELLO reserves a seat until its READY or for 10 s. When
> every seat nobody sits in is reserved, a HELLO from a new endpoint is answered with a WELCOME
> the server keeps nothing for (the session ID is derived from the endpoint, seat, second and
> the run's secret, top bit set); its READY within 10 s takes the seat. REJECT for capacity
> therefore means that every seat has a client, or that the endpoint holds a session of another
> attempt. The host sets `P2eNetServer.secret` to a value a stranger cannot guess. This is not
> authentication.

C24, **Seats**, add: "The 5 s is for a seated client; a reservation by HELLO is as in C14."

## Not done

- No short version in CTest.
- One console only; two consoles against one server were not run.
- The desktop GL clients were not in the long runs (the scripted client over the console's client
  states was).
- The impairment is the relay's model, not a real network.
- Hardware validation is pending.
