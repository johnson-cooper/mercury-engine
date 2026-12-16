# M-012 headless two-player server: report

Worker: Claude (claude-sonnet-5-5, high), branch `johnson-cooper/mercury-headless-server`,
base `0930185`. Complete against the brief. No protocol, packet layout or `runtime/common/`
change.

## What was built

- Session (`p2e/session.h`): `p2e_net_client_send`, `p2e_net_server_send`,
  `p2e_net_client_receive_snapshot`, `p2e_net_server_receive_input`, result
  `P2E_NET_DELIVERED`. The client now uses the server's wrap-aware ACK-head rule
  (`P2eNetClient.sequence_wrapped`). The old receive calls still ignore game messages.
- Game layer: `p2e/netgame.h`, `runtime/net/src/netgame.c`.
- `tools/netplay/{server.c,client.c,host.h}`, CMake targets `netplay_server`, `netplay_client`,
  `p2e_netgame`.
- Tests: additions to `test_session.c`; `test_netgame.cpp` (also writes the two-actor PAK);
  `netplay_test.cmake` (CTest `netplay`).
- `CMakeLists.txt`: configuring fails if `p2e_runtime`, `p2e_cooker`, `p2cook`, `p2e_document`
  or `mercury_editor` links or compiles network code.

## Run it

```powershell
build\Release\p2e_netgame_tests.exe --pak demo.pak   # platformer with a second actor
build\Release\netplay_server.exe --pak demo.pak --actor 12345678abcdef01
build\Release\netplay_client.exe --pak demo.pak --actor 12345678abcdef01 --ticks 600   # twice
```

All options are in the headers of `server.c` and `client.c`.

## Choices made inside the brief

- `--actor <hex ID>` (repeatable, up to 8, one per scene) is required: PAK 6 does not mark a
  second actor. In each scene the first ID that `p2e_actors_bind` accepts is used.
- The server steps once `--wait` players (default 2) are established. Before that, and for 1 s
  after `--ticks`, it repeats the current snapshot, so idle clients stay and a lost final
  snapshot is resent. The client program ignores tick 0 until it has a snapshot.
- Client command clock: kept 6 to 16 ticks ahead of the newest snapshot; outside that it is set
  6 ahead and the sample history is kept.
- Scene change: the server rebinds, and stops for good if the new scene has no listed actor.
  The client stops with a message and exit code 3; it does not follow.
- Server counters: `duplicate` and `old` are mostly the normal redundancy of four samples per
  INPUT. `repeated` and `neutral` count only after a slot's first command.
- The programs bind no script behaviours; scripts in a PAK do nothing and the server warns.

## Results (2026-12-15, Windows 11)

MSVC 19.44, `cmake --build build --config Release`, editor on. The first build had one C4701
warning in `netgame.c`, fixed; the rebuilds had none.

- `ctest --test-dir build -C Release`: 27/27 passed.
- `netplay` (server and two clients, real UDP on 127.0.0.1, 10 percent of every side's sends
  dropped, 360 ticks): both clients ended with the server's positions. Lost 21, 35 and 52
  datagrams. Per slot: applied 350, repeated 0, neutral 0, old 0, early 0; duplicates 930/862.
  8 repeats passed, and one run with 14 busy loops on 12 logical processors.
- In-process, 10 percent loss, 5 percent duplication, up to 3 ticks extra delay, 600 ticks:
  repeated 0, neutral 0. Same seed gives the same trace with differently filled memory.
- In-process, 60 percent loss after the handshake, 1200 ticks: repeated 225 and 241, neutral 2
  and 5, 1845 datagrams lost, both clients still agree.
- Strict GCC 16.1 (`-std=c99 -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion
  -Wno-sign-conversion`): `runtime/net/`, both programs and `test_session.c` clean.
- WSL Ubuntu, GCC 15.2, `P2E_ASAN=ON` (address and undefined): net, session, udp, netgame,
  netplay 5/5 passed; no warnings from these files.
- By hand: `--script` input; "server full", "different content", malformed script, missing and
  unknown actor, no server.
- Offline: PS2Build staged ELF (`build/ps2-net-check/`) has no `p2e_net`, `p2e_udp`,
  `p2e_netgame` or `lwip_` symbol (`p2e_actors`/`p2e_world` control present).
  `p2e_runtime`, `p2e_cooker`, `p2e_document` and `p2e_imgui` libraries have no `p2e_net` or
  `p2e_udp` symbol; `mercury-engine.exe` and `p2cook.exe` import no Winsock. The CMake guard was
  checked by linking `p2e_netgame` into `p2e_document`: configure failed.

## Sizes and bandwidth (64-bit host)

| State | Bytes |
|---|---:|
| Session slot + game slot | 48 + 372 |
| Server: session + game (includes the world struct) | 784 + 2568 |
| Client: session + game | 72 + 128 |
| Scene arena for the test PAK | 3104 |

Each client sends 76-byte INPUT at 60 Hz: 4560 B/s of UDP payload, about 6240 B/s with IPv4 and
UDP headers. The server sends each client a 72-byte SNAPSHOT at 15 Hz: 1080 B/s, about
1500 B/s with headers. Measured with 10 percent loss: client out 4559, in about 975; server out
2142, in 7977 (B/s of payload).

## Limits and follow-ups

- **Round trip.** The command lead is fixed. With a fixed in-process delay of 1 to 3 ticks each
  way every command applied; at 4, 6 and 10 ticks each way none did and the actors never moved
  (temporary test change, not committed). Fine on a LAN, not over the internet. A fix needs the
  client to estimate the round trip, for example from the ACK carried by SNAPSHOT.
- A gap over 15 ticks releases the buttons, so a button still held then presses again (D-019).
- There is no disconnect message: a slot frees after 15 s of silence.
- `p2e_netgame_client_apply` moves the two actors only, not the primary's children or the
  camera (M-026).
- Not run: macOS, two machines, long soak, emulator, hardware. No PS2 network client exists.
- Not updated, outside this task's files: README, `DEVELOPMENT_STATUS.md`, `TESTING.md`,
  website and the shared orchestration records.
