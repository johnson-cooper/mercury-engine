# M-056 Network racing: progress

Worker: Claude (claude-sonnet-5-5), branch `johnson-cooper/mercury-netrace`, base `fd63d84`.
This file ends as the report. Shared records and contracts are not edited by the worker.

## Done (commits)

1. `d51dac8` RACE_SNAPSHOT (kind 10) codec with golden bytes, race profile core (`runtime/net/netrace.[ch]`),
   vehicle calls for prediction and the computer driver (additive; the vehicle step is unchanged).
2. `6fca24d` networked scene `scenes/online.p2scene`, `netdirector` view script, `p2e_netrace_tests` (CTest `netrace`).
3. `e02faa1` racing server, bot and desktop client; `ai` and `grace` settings; the pilot follows the track.
4. (this commit and the ones after it) PS2 client branch, `network_race.c`, `network.mjs` case `race`, hostile and soak
   for the racing server, docs. See the git log.

## Next

- Run `tests/emulator/network.mjs` with `P2E_NETWORK_ONLY=race` (the PS2 build has not been compiled yet at the time of writing).
- hostile, soak (5 min), ASan, `suite.ps1` once (runtime/common changed: `race.c`, `vehicle.c`), MEMORY_BUDGETS, BENCHMARKS, TESTING.

## Uncommitted

See `git status`.

## How to check

    cmake --build build --config Release
    ctest --test-dir build -C Release            # netrace, srvconfig, core.racing, core.roundtrip ...
    node tests/emulator/network.mjs <p2cook> <arena server> <arena desktop> <rpg server> <rpg desktop>   # P2E_NETWORK_ONLY=race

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

- The unit tests were written after the code, not before. The golden bytes of the codec were computed by hand, independently of the codec.
- A first version of the test `main` returned 0 without `checkResult()`; fixed. The `race` test first needed only the computer's cars
  to finish; the pilot of the people's cars was driving in circles (its prediction does not run the race, so it never saw the next
  checkpoint and turned back for it). The test now needs both people's cars to finish; the pilot passes the gates itself.
