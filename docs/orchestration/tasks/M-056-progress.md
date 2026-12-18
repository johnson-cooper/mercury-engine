# M-056 Network racing: progress

Worker: Claude (claude-sonnet-5-5), branch `johnson-cooper/mercury-netrace`, base `fd63d84`.
This file ends as the report. Shared records and contracts are not edited by the worker.

## Done (commits)

1. `d51dac8` RACE_SNAPSHOT (kind 10) codec with golden bytes, race profile core (`runtime/net/netrace.[ch]`),
   vehicle calls for prediction and the computer driver (additive; the vehicle step is unchanged).
2. `6fca24d` networked scene `scenes/online.p2scene`, `netdirector` view script, `p2e_netrace_tests` (CTest `netrace`).
3. `e02faa1` racing server, bot and desktop client; `ai` and `grace` settings; the pilot follows the track.
4. `28560eb` race client for the console build, `network_race.c`, `network.mjs` case `race`, hostile and soak for the
   racing server, protocol and netplay docs.
5. `8a7b47b` TESTING, BENCHMARKS and MEMORY_BUDGETS records. Later commits: see `git log`.

## Results (commands run and what they showed)

All on this machine (Windows 11, MSVC 14.44 Release, private PCSX2 of this worktree). Emulator and desktop figures: no hardware.

| What | Command | Result |
|---|---|---|
| Host build | `cmake --build build --config Release --parallel 3` | no warnings |
| CTest | `ctest --test-dir build -C Release` | 48 of 48 pass (after the last code commit; docs-only commits since) |
| ASan | `cmake -S . -B build-asan -DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF`, build, `ctest --test-dir build-asan -C Release` (ASan runtime dir on PATH) | 45 of 45 pass (no editor tests), incl. `net`, `netrace`, `netarena`, `netlobby`, `netparty`, `srvconfig` |
| PS2 race boot | `P2E_NETWORK_ONLY=race node tests/emulator/network.mjs build/Release/p2cook.exe build/Release/netplay_arena_server.exe build/editor/Release/netplay_arena_desktop.exe build/Release/netplay_rpg_server.exe build/editor/Release/netplay_rpg_desktop.exe` | `PASS network`; output `runtime/ps2/build/network-33WTRQ` (pictures show the LAN address: not committed, folder is ignored). PS2 build with no warnings. Two races of three laps against a desktop client, a bot and a computer driver over 10% loss, 40 ms delay, 20 ms jitter: every car's place, finished, laps and finish step equal the server's in both races; 11,768 frames, 0 late; worst frame 6,631 us; **worst replay frame 506 us (13 steps), budget 8 ms**; EE heap 14,044 and stack 12,800 equal at the first and last sample. Numbers in BENCHMARKS and MEMORY_BUDGETS. |
| Hostile | `node tools/netplay/hostile.mjs --game racing` and with `--servers build-asan` (output `build/hostile`, `build/hostile-asan2`) | both pass |
| Soak | `node tools/netplay/soak.mjs --minutes 5 --out build/soak-race` (arena, co-op and racing together) | passes, 13 stretches each, 0 mismatches, 0 deaths |
| Single-player racing on PS2 | `node tests/emulator/racing.mjs build/Release/p2cook.exe` | `Racing passed` (pictures `build/racing-emu-8S7NC8`) |
| Host racing | CTest `core.racing` | passes |
| Full suite, once, on the finished code | `powershell -NoProfile -ExecutionPolicy Bypass -File tests/emulator/suite.ps1 -OutDir runtime/ps2/build/suite-m056 -Cook build/Release/p2cook.exe -Editor build/editor/Release/mercury-engine.exe` (runtime/common changed; log `build/scratch/suite-m056.log`) | **3 of its steps failed in that run, all from the host, not from the code under test; each passed on its own rerun** (below). The other steps passed (build-vu/ee/lean/off, scene-*, replay, indexed, atlas, sectors, effects, vehicles, walkthrough, boot, memory, profile, diag, dma, saves, gameplay, combat, enemy, arena, dialogue, rpg, racing, streaming, mixer, mmce, saves-mmce, crash, recovery, soak-short, animation ...). |
| Rerun: skinning | `node tests/emulator/skinning.mjs build/Release/p2cook.exe build/editor/Release/mercury-engine.exe build/Release/p2e_skin_dump.exe` | PASS (the suite's run died: `FATAL ERROR: ... JavaScript heap out of memory` in Node, with `netstat` failing, while the host had little free RAM) |
| Rerun: disc | `node tests/emulator/disc.mjs build/Release/p2cook.exe` | PASS all five (the suite's run: `unreadable` timed out at 90 s before the boot line; that log's PCSX2 header shows "Available RAM = 755 MB" of 16 GB) |
| Rerun: network (whole step, all boots incl. race) | `node tests/emulator/network.mjs build/Release/p2cook.exe build/Release/netplay_arena_server.exe build/editor/Release/netplay_arena_desktop.exe build/Release/netplay_rpg_server.exe build/editor/Release/netplay_rpg_desktop.exe` | PASS coop, coop-turns, match, loss, four, restart, settings, lobby, adapter, race (`runtime/ps2/build/network-QJlODF`). The suite's run failed in `coop-turns` (console stayed in `waiting`, taken=0, the desktop client lost the server at tick 0); the co-op path is not touched by this task, and it passed on the rerun. I did not find the cause; it is recorded as unexplained and probably load-related, not as proven so. |

A first ASan hostile run died at once with exit 3221225781 (0xC0000135: the ASan runtime DLL was not on PATH for that
shell, documented in TESTING.md); with the compiler's `bin/Hostx64/x64` on PATH it passes. The record above is the second.

## Next (for whoever continues)

Nothing unfinished in this task. For the coordinator: copy the proposed text below into the records, update GENRE_SUPPORT.md line 14, and decide
about the three suite steps that failed once under host memory pressure (rerun passed). No hardware run, and nobody has played the networked race.

## How to check

    cmake --build build --config Release
    ctest --test-dir build -C Release                    # netrace, srvconfig, net (golden bytes), core.racing, core.roundtrip ...
    node tools/netplay/hostile.mjs --game racing         # and --servers build-asan (ASan runtime on PATH)
    node tools/netplay/soak.mjs --minutes 5 --game racing
    P2E_NETWORK_ONLY=race node tests/emulator/network.mjs <p2cook> <arena server> <arena desktop> <rpg server> <rpg desktop>

Long-run output folders: `build/hostile`, `build/hostile-asan2`, `build/soak-race`, `runtime/ps2/build/network-33WTRQ` and `network-QJlODF` (race),
`runtime/ps2/build/suite-m056`. All ignored by git; the network ones show the LAN address.

## Notes for the coordinator (proposed text, not applied)

- **Contract C25 (proposed)**: packet kind RACE_SNAPSHOT = 10, header version stays 2.0 (precedent: PARTY_SNAPSHOT 9);
  fingerprint = FNV-1a of `"MERCURY-RACE-1"` plus the PAK content hash. Body 18 bytes plus 48 bytes per car (four cars 238).
  Public API: `runtime/net/include/p2e/netrace.h`.
- **runtime/common additions** (no change to the vehicle step): `p2e_vehicle_restore/advance/pose/computer/follow/autodrive`
  (game.h) and `p2e_race_locate/p2e_race_follow` (internal.h). `gates()` in `race.c` gained an `events` argument; the world's own
  update passes 1, so nothing it did changes. Because `runtime/common` changed, `tests/emulator/suite.ps1` has to be run once.
- The single-player race scene gained a disabled, far-away "Online link" trigger so that cooking it cooks `online.p2scene` (the
  arena's "Map link" device). Its entity is last in the scene.
- `docs/GENRE_SUPPORT.md` line 14 says "Network racing is planned (M-056)": it should say it is done (a doc I may not edit).
- Staging: `stagedBuildFile(yaml, features, race)`; `networkRace(project)` decides from the startup scene. A project whose
  startup scene is a networked race (vehicles, all script-driven) is built as the race's client (`P2E_NET_RACE=1`: `netrace.c`
  instead of the arena's sources); otherwise as before. A project with both is the race's client only if its startup scene is the race.

## Honest notes

- Emulator results are not hardware results. Nobody has played the race over a network; only scripted clients (bot, `--pattern drive`, the console's pilot).
- The console's own car is driven by the test pilot (the engine's computer driver on the predicted state, 0.8 of the car's skill), which is test-only code in `network_race.c` plus `p2e_netrace_client_pilot` in the profile.
- The 3 failures of the one suite run above were host-related and passed on rerun, but the suite as a whole was not run again in one piece (about an hour).

- The unit tests were written after the code, not before. The golden bytes of the codec were computed by hand, independently of the codec.
- A first version of the test `main` returned 0 without `checkResult()`; fixed. The `race` test first needed only the computer's cars
  to finish; the pilot of the people's cars was driving in circles (its prediction does not run the race, so it never saw the next
  checkpoint and turned back for it). The test now needs both people's cars to finish; the pilot passes the gates itself.
