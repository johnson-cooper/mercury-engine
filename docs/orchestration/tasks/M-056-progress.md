# M-056 Network racing: progress

Worker: Claude (claude-sonnet-5-5), branch `johnson-cooper/mercury-netrace`, base `fd63d84`.
This file ends as the report. Shared records and contracts are not edited by the worker.

## Done (commits)

1. `d51dac8` RACE_SNAPSHOT (kind 10) codec with golden bytes, race profile core (`runtime/net/netrace.[ch]`),
   vehicle calls for prediction and the computer driver (additive, the vehicle step is unchanged).
2. `6fca24d` networked scene `scenes/online.p2scene`, `netdirector` view script, `p2e_netrace_tests` (CTest `netrace`):
   basics, bad configs, snapshot, a 2 people + 2 computer race of three laps over a lossy link with results and a
   second race, leaves and rejoins in every lifecycle state.

## Next

- srvconfig keys `ai`, `grace`; `netplay_racing_server`; `racing_bot`; desktop client; PS2 client and `network.mjs` case `race`.
- hostile, soak (5 min), ASan, docs, `tests/emulator/suite.ps1` once (runtime/common changed: `race.c`, `vehicle.c`).

## Uncommitted

Nothing at the time of writing.

## How to check

    cmake --build build --config Release --target p2e_netrace_tests
    ctest --test-dir build -C Release -R "netrace|racing|^net"

## Notes for the coordinator (proposed text, not applied)

- Contract C25 (proposed): packet kind RACE_SNAPSHOT = 10, header version stays 2.0 (precedent: PARTY_SNAPSHOT 9);
  fingerprint = FNV-1a of `"MERCURY-RACE-1"` plus the PAK content hash. Body 18 bytes plus 48 bytes per car (four cars 238 bytes).
- Runtime/common additions (no change to the vehicle step): `p2e_vehicle_restore/advance/pose/computer/autodrive`, `p2e_race_locate`.
- The single-player race scene gained a disabled, far-away "Online link" trigger so that cooking it cooks `online.p2scene`
  (same device as the arena's "Map link").

## Honest notes

- The unit tests were written after the code, not before. The golden bytes of the codec were computed by hand, independently of the codec.
- A first version of the test `main` returned 0 without `checkResult()`; fixed, the test now fails on any failed CHECK.
