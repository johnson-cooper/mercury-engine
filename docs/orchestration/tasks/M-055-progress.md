# M-055 progress and report (worker, branch johnson-cooper/mercury-lobby, base 3561cb6)

State: all acceptance work is done and committed; nothing is uncommitted. Last code commit before this file: f11c589.

## Commits (3561cb6..HEAD)

| Commit | What |
|---|---|
| ee98443 | `netmatch`: the lifecycle state machine, with unit tests (CTest `netmatch`) |
| 248d4b5 | `srvconfig`: the config parser and tests (CTest `srvconfig`, written first, did not build until the parser existed) |
| 70f7d65 | match block in WORLD_SNAPSHOT, golden bytes and codec tests |
| ddc0cc2 | arena server lifecycle, client scene following, match view, script modes |
| 7df95f9 | second arena map in the template, draw result, fingerprint test |
| e18f3c7 | server lifecycle, configuration, log and statistics; bot ready and scene changes |
| e6c7004 | CTest `netlobby`: scripted matches with leaves and rejoins over the impaired link |
| 1c75214 | PS2 client follows scene changes and reports the match; desktop status; staging |
| 8735931 | PS2 network checks (lobby boot); backslash allowed in log and pak paths |
| bbec8dd | docs (MULTIPLAYER, NETWORK_PROTOCOL with golden bytes); soak runs the lifecycle |
| 56baaf9 | TESTING and BENCHMARKS |
| f11c589 | CTest `serverlog`; the log is opened in binary mode (see below) |

## What was built

- **Lifecycle** (`runtime/net/include/p2e/netmatch.h`, `src/netmatch.c`): waiting, ready check, countdown, playing, results; bounded,
  no allocation, no game rules. Events LOAD_MAP, BEGIN, FINISH, TIME_UP, CANCELLED, ABANDONED. The server steps the machine every
  tick and the world only while playing.
- **Ready** is an ordinary Start or Cross held by a seated seat, read from the existing INPUT path.
- **Wire**: the WORLD_SNAPSHOT body prefix grows from 16 to 18 bytes (state and seats, seated and ready masks, seconds left). Largest
  datagram 1198 bytes. Header version stays 2.0; the arena fingerprint string changes to `MERCURY-FPS-2` so a pre-M-055 arena
  peer is refused at the handshake. PARTY_SNAPSHOT and the RPG server are untouched.
- **Joins, leaves, rejoin**: stated in `docs/MULTIPLAYER.md` (Seats) and tested in `netlobby`. A leave in the countdown stops it; a leave in play
  keeps the seat for the rejoin timeout (`rejoin`, default 15 s, 3 to 3600) then frees it and removes the body; a join between matches takes a
  seat for the next; a late joiner is seated and spectates until the script's own respawn (about 2 s), changing nobody else's state.
- **Rotation, limits, results**: `rotation` of 1 to 8 maps (number 1 is the startup scene, then the other scenes in PAK order), score limit
  (1 to 99), time limit (leader of the four side scores wins; tie is a draw), results to all clients, scores reset per match. The template now
  has two maps ("Foundry Circuit", "Cooling Yard"). Clients (desktop, bot, PS2) follow scene changes (D-034 for the arena is superseded:
  `network_scene` and `network_entered` now serve the arena as well).
- **Mode variable 47** (the one free replicated variable) carries hosted, playing and the score limit to the script, which hides Start-restart when hosted.
- **Config** (`p2e/srvconfig.h`): `key=value`, at most 4096 bytes, bounded parse, errors read `line N: ...`; flags win; no path, command or script from values
  beyond a plain log and pak path (no shell characters; backslash allowed because Windows paths need it).
- **Log** (`tools/netplay/serverlog.h`): two files of at most half the cap each, ISO UTC plus uptime, no addresses; start, joins, leaves and why, match
  start and end with scores, rotation; every `stats` seconds tick p50/p95/p99/worst, bytes per second each way in total and per seat, lost,
  refused, bad, server memory.
- **Clients**: the arena desktop client and the bot press Start in the ready check and show the lifecycle line; the PS2 client shows it on screen and in
  its `P2E net` line (`match=`).

## Commands run and actual results

All on this Windows machine, MSVC Release, build tree `build/`.

- `cmake --build build --config Release` (full, then `--clean-first` of the net targets): no warnings.
- `ctest -C Release -j 4`: **47 of 47 passed** (adds `netmatch`, `srvconfig`, `netlobby`, `serverlog`; `netarena`, `netparty`, `netplay`, `core.*` still pass).
- ASan (`-DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF`; runtime DLL from the BuildTools folder on PATH): `p2e_netmatch_tests`, `srvconfig`, `net`, `session`, `netgame`, `netarena`, `netparty`, `netlobby`, `netplay`
  all pass with no report. Also the ASan server with two ASan bots over real UDP for 55 s, a config file and a log: 6 matches ended, no report; a config with
  `score_limit=0` stops with `error: bad.cfg: line 3: score_limit is 1 to 99`, exit 1. The ASan tree was removed afterwards.
- `node tools/netplay/hostile.mjs --build build --out build/m055-hostile`: **PASS** (arena and coop).
- `node tools/netplay/soak.mjs --build build --out build/m055-soak-5min-b --minutes 5`: **PASS**, both games, all 13 stretches, 0 state mismatches, 0 deaths.
  The first attempts failed, for two reasons that are in the plan, not in the server: seats held 15 s block a rejoin within a 23 s stretch, and 20 s outages do not fit
  a 23 s stretch (the unchanged co-op server failed the same stretches). Fixed in `soak.mjs` for short runs only: `--rejoin 6` for the arena, and outages capped at 40% of a stretch.
  The 30-minute plan is unchanged except for `--rejoin 6` and the lifecycle flags on the arena server; **a 30-minute run was not made**.
- `P2E_NETWORK_ONLY=arena node tests/emulator/network.mjs ...` (private PCSX2): match, loss, four, restart, settings PASS (output `runtime/ps2/build/network-nB6jYs`; its lobby
  boot failed to start the server because the log path had backslashes, fixed).
  `P2E_NETWORK_ONLY=lobby`: **PASS**, `runtime/ps2/build/network-UOKSWN`: console, desktop client and bot, rotation of two maps, ready check, three matches in a row on map 1, 2, 1;
  4200 connected frames, 0 late; 2 scene loads of 50.05 ms (counted apart); heap 12,572 and stack 12,976 bytes unchanged from the first load to the end.
  `P2E_NETWORK_ONLY=coop`: **PASS** (`network-8Gsr75`): the RPG checks, including the turns and the rejoin boot, still pass.
- `node tests/emulator/arena.mjs build/Release/p2cook.exe` (the non-network arena with the changed template): pass, 0 late frames (`build/arena-emu-J2qvC1`).
- PS2 builds: `network.mjs` asserts no `warning:` in the PS2Build output for both games; it passed.
- `tests/emulator/suite.ps1` was **not run**: only `runtime/net` and `runtime/ps2/net` changed under `runtime/`, so the brief does not ask for it.

## Output folders (mine; safe to delete)

`runtime/ps2/build/network-nB6jYs`, `network-UOKSWN`, `network-8Gsr75`; `build/m055-hostile`; `build/m055-soak-5min-b`; `build/arena-emu-J2qvC1`. The emulator pictures and logs show the LAN address: do not publish them.

## Findings during the work

- The log was opened in text mode, so on Windows each newline was two bytes and the files could pass the cap. Fixed (binary mode) and covered by CTest `serverlog`.
- A new client session from an endpoint that still holds a seat is refused as full until the old session expires (existing protocol rule). It is why a restarted client waits up to the rejoin time.
- `tools/asset_cooker/staging.cpp` is outside the ownership list: it needed `net/src/netmatch.c` added to the staged network sources, or no PS2 network build links. It is one line.

## Not done, not proven

- No real console, no pads or humans, no two-computer run: PCSX2, desktop bots and scripted clients only. Emulator results are not hardware results.
- No 30-minute soak with the lifecycle, and not the console's long run (`P2E_NETWORK_SOAK`).
- A real-UDP CTest of the server's `--config` path is not in CTest (the parser and the bad-config message are covered by `srvconfig` and one manual run).
- Rotation numbers are ordinal (1 is the startup scene, then PAK order), not scene IDs.
- With one seat the HUD says "N OF 1". The RPG has no lifecycle (ready off, no rotation).
- The co-op PS2 test and the arena checks other than the lifecycle one keep the first result up (`--results 120`) to compare final states.

## Proposed text for the coordinator (I did not edit the contracts or other records)

**Contract (INTERFACE_CONTRACTS, arena profile).** The arena profile's content fingerprint is FNV-1a-64 over `MERCURY-FPS-2` and the PAK content hash
(`MERCURY-FPS-1` before M-055). WORLD_SNAPSHOT bytes 14 to 17 of the body are the match block: byte 14 state (low nibble, 0 waiting, 1 ready check, 2 countdown, 3 playing, 4 results) and
seats (high nibble, 1 to 4); byte 15 seated mask (low nibble) and ready mask (high nibble, subset of seated, zero outside the ready check); bytes 16 and 17 seconds left, u16 LE. A
snapshot with state above 4, seats above 4 or ready not seated is rejected. Largest datagram 1198 bytes. A client that receives a snapshot naming another scene
of its PAK leaves its scene and enters that one (`p2e_netarena_client_entered` after `p2e_world_init`); an unknown scene is counted as mismatched and ignored. The header stays 2.0. Replicated variable 47 is
the arena's mode word (bit 16 hosted, bit 17 playing, bits 0 to 7 score limit). `P2eNetPlayGame.match` exposes `P2eNetMatchView`.

**Changelog.** Arena server: match lifecycle (ready check, countdown, results, next map), map rotation, score and time limits, `--config` file, bounded server log with periodic
tick, bandwidth and memory statistics. Arena template: second map "Cooling Yard". Desktop, bot and PS2 clients follow the server's scene changes and show the lifecycle. Arena peers from before
this change cannot join (fingerprint `MERCURY-FPS-2`); the co-op game is unchanged.

**Known issues.** No hardware or human testing; late joiners wait for the script's respawn (about 2 s); a reconnecting client takes a free seat like a new one and is refused as full while all are
held; rotation numbers are ordinal; single-seat HUD reads "N OF 1"; the 30-minute lifecycle soak and the console's long run are not yet made.

## How to check

```powershell
cmake --build build --config Release; ctest --test-dir build -C Release
node tools/netplay/hostile.mjs --build build --out build/hostile-x
node tools/netplay/soak.mjs --build build --out build/soak-x --minutes 5
$env:P2E_NETWORK_ONLY = 'lobby'; node tests/emulator/network.mjs build/Release/p2cook.exe build/Release/netplay_arena_server.exe build/editor/Release/netplay_arena_desktop.exe build/Release/netplay_rpg_server.exe build/editor/Release/netplay_rpg_desktop.exe
```
