# M-055 progress (worker, branch johnson-cooper/mercury-lobby, base 3561cb6)

## Done (committed)
- State machine `runtime/net/src/netmatch.c` + unit tests (`netmatch`), config parser `srvconfig.c` + tests (`srvconfig`).
- Wire: WORLD_SNAPSHOT match block (header stays 2.0, body prefix 16 -> 18 bytes, largest datagram 1198);
  arena profile fingerprint `MERCURY-FPS-2`; golden bytes and codec tests updated.
- Arena server lifecycle, client scene following, match view; arena script (hosted mode var 47); template with two maps.
- Server: config file, flags, bounded two-file log with periodic summaries (`tools/netplay/serverlog.h`).
- Desktop client and bot follow scenes and press Start in the ready check.
- CTest `netlobby`: scripted matches with leaves and rejoins over the impaired in-process link.
- PS2 client: `network_scene` / `network_entered` for the arena, `match=` in the `P2E net` line.

## Next
- PS2 emulator run (`tests/emulator/network.mjs`, lobby check), ASan, hostile.mjs, 5-minute soak.mjs, docs.

## Uncommitted
- tests/emulator/network.c, network.mjs, runtime/ps2/net/network.c (match said) - being tested.

## How to check
- `cmake --build build --config Release`; `ctest --test-dir build -C Release`.
- Emulator: `P2E_NETWORK_ONLY=arena node tests/emulator/network.mjs build/Release/p2cook.exe build/Release/netplay_arena_server.exe build/editor/Release/netplay_arena_desktop.exe build/Release/netplay_rpg_server.exe build/editor/Release/netplay_rpg_desktop.exe`
  (private instance only; output folder `runtime/ps2/build/network-*`).

## Output folders
- runtime/ps2/build/network-nB6jYs (run 1: match, loss, four, restart, settings PASS; lobby failed to start, path rule, fixed)
- runtime/ps2/build/network-UOKSWN (lobby PASS, 3 matches over 2 maps), network-8Gsr75 (coop and coop-turns PASS)
- build/m055-soak-5min (5-minute soak, mine); build/m055-hostile (passed), build/m055-soak-smoke (4 min, failed on seat-hold timing, superseded)
