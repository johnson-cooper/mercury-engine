# M-039 report: arena replication (C14)

Base: `86fa4db` on `johnson-cooper/mercury-arena-net`. Worker: Claude, claude-sonnet-5-5.
C14 is implemented. Nothing was pushed.

## Commits

- `cff65e9` runtime: first-person second actor, actor and view calls, rules/view behaviours, camera
  choice; WORLD_SNAPSHOT (kind 8) codec and session send/receive; netgame queue and clock shared.
- `34b8c7a` arena script split into rules and views; second player in the template.
- `7aee054` `runtime/net/src/netarena.c`, `netplay_arena_server`, `netplay_arena_desktop`, codec,
  runtime and impaired loopback tests (CTest `netarena`).
- `ee7170f` a client shrinks its own player's body, which its camera sat inside.
- `9c068e3` `NETWORK_PROTOCOL.md`, `MULTIPLAYER.md`, `GAMEPLAY.md`.

## Results (at `9c068e3`, Windows, 2026-12-16)

- MSVC Release, all targets: `cmake --build build --config Release --parallel 4`, no warnings.
  One earlier run of this command returned 1 with no error or warning line in its log; the next
  run returned 0. The cause is not known.
- `ctest --test-dir build -C Release -j4`: 30 of 30 passed.
- ASan (`build/asan`, `-DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF`, RelWithDebInfo): 27 of 27 passed,
  no findings. The editor targets were not built under ASan. Built at `ee7170f`; only documents
  changed after it.
- `node tests/emulator/arena.mjs build/Release/p2cook.exe` (private PCSX2 instance, at `ee7170f`):
  passed, PS2Build without warnings, result line unchanged
  (`score=5:0:1:1 winner=1 arc=3 pulse=2 deaths=1 respawns=1 around=1 dropped=0 input=bbcb9a4b`).
  Emulator only; no console was used.
- `node tools/netplay/desktop-demo.mjs --check ...` (2D clients, at `ee7170f`): both captures show
  the authoritative positions. The `netplay_desktop` CTest is Linux only and was not run.
- `p2e_netarena_tests` (10% loss, 5% duplicates, delay 3 and jitter 3 ticks): side 0 won 5:2:2:4
  after 1478 ticks; the two people killed 5 and 2 times and died 3 and 4 times; both clients equal
  the server. 844 snapshots, 379 bytes on average, 381 at most (UDP payload); 10 entities at most,
  0 omitted; server 4.4 us a tick on average, 57 at worst, on this desktop. 394 datagrams lost.
- Windowed match over loopback UDP: 11 entities at most, 399 bytes at most, server 21.7 us a tick
  on average and 54 at worst over 240 ticks, both clients' state lines equal the server's.

## Screenshots

`build/arena-match/t150/` and `t200/`: `client1.bmp`, `client2.bmp` and `both.png` (side by side).
Each pair is from one match and shows the other player. Looked at. `build/arena-match/run.sh
<ticks>` repeats a match; `build/` is not in git.

## For the coordinator

- Added beyond C14's list: `p2e_set_camera`, and `p2e_scale` for the view to hide its own body
  (the other ways either changed replicated state or needed a renderer change).
  `P2eWorld` and `P2eBehaviour` (`.view`) gained fields.
- C14 in `INTERFACE_CONTRACTS.md` still says planned. `CHANGELOG.md`, `README.md` and the website
  are outside this task and were not touched.

## Not done or not covered

- No human has played it; no gamepad, no second computer, no Linux or macOS run.
- The client has no audio, prediction or lag compensation; jump and movement sounds are not
  replicated; players pass through each other; keyframe animations and spins do not run on a
  client; a change to another scene stops it. All are in `MULTIPLAYER.md`.
