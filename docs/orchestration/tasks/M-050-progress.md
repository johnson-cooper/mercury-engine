# M-050 Network co-op role-playing slice: report

Worker: Claude (claude-sonnet-5-5, effort high). Base: 40d9f5c. Branch `johnson-cooper/mercury-coop`.
All PS2 results are from PCSX2 (this worktree's private instance). **Nothing has run on a console.**

## Status

Code, host tests, ASan and the co-op PCSX2 checks are done. The combined emulator suite is running
(output `runtime/ps2/build/suite-m050`); its results and the size figures are still to be added.

## What was built

- Wire: `PARTY_SNAPSHOT` (kind 9), complete state in each one; version stays 2.0 because no other
  message changed. Golden bytes, truncations, damaged fields and fuzz in `tests/unit/net/test_net.c`.
- `runtime/net/netparty`: server and client of the two-player 2D game. `netplay` now drives either
  game through `P2eNetPlayGame`.
- `samples/rpg/scripts/rpg.c`: co-op rules. Single player is unchanged (`core.rpg`, same lines).
- `tools/netplay`: `netplay_rpg_server`, `netplay_rpg_desktop`, `rpg_bot.h` (scripted player).
- PS2: the `network` feature no longer needs `3d`; the client of a party game follows scene changes.
- Tests: CTest `netparty`; `network.mjs` with two co-op boots and `network_rpg.c`; `features.mjs`
  builds the network with and without 3D.
- Docs: `NETWORK_PROTOCOL.md`, `MULTIPLAYER.md` (rules, reconnect, saving), `GAMEPLAY.md`,
  `TUTORIALS.md`, `TESTING.md`, `MEMORY_BUDGETS.md`.

## Rules, reconnect and saving

In `docs/MULTIPLAYER.md`, "Co-op role-playing game". In short: shared bag, quest, level and screen
text; health per player; who opens a talk or bag leads it while the level waits; turns pass to the
other player after each foe strike; a downed player is helped up (10 HP) or restored at the next
level, and the party falls when nobody present stands; a door takes both. A seat silent for 5 s is
freed, the other plays on, the game waits with nobody seated, and whoever joins gets the whole
state. No save: the title hides Continue and the bag hides Save game and Quit to title.

## Commands and results

| Command | Result |
|---|---|
| `cmake --build build --config Release` (MSVC 19.44) | no warnings |
| `ctest --test-dir build -C Release -j4` | 43 of 43 passed |
| the same in `build-asan` (`-DP2E_ASAN=ON`; tree removed afterwards) | 43 of 43 passed |
| `node tests/emulator/features.mjs build/Release/p2cook.exe` | passed |
| `P2E_NETWORK_ONLY=coop node tests/emulator/network.mjs ...` | both boots passed |
| `p2cook export` of the co-op build | five files written; not booted from them |

Host test `netparty` (scripted players, impaired link), per client in UDP payload:

| Game | Ticks | Rejoins | Datagrams lost | Down / up B/s | Largest datagram |
|---|---:|---:|---:|---:|---:|
| Real time, drops in a dialogue, the village and a fight | 5,051 | 3 | 1,168 | 3,223 / 3,668 | 267 |
| Turns, drops in a dialogue, village, fight and vault | 7,098 | 5 | 1,667 | 3,149 / 3,577 | 259 |
| Real time, one player downed, then both | 4,827 | 0 | 1,394 | 3,718 / 4,551 | 275 |

Each made the views agree with the server at 18 to 20 checkpoints; scene changes ran over 60% loss.

PCSX2, `network.mjs` (second run, one of each):

| Boot | Ticks | Frames late | Work avg / worst (us) | Down / up B/s |
|---|---:|---|---|---|
| Console is P1, real time, clean | 5,151 | 0 of 5,407; 4 loads at most 16,684 us | 621 / 2,600 | 3,549 / 4,559 |
| Console is P2, turns, 10% loss, +40 to 60 ms, desktop leaves and returns | 7,074 | 0 of 7,297; 4 loads at most 16,684 us | 664 / 2,722 | 3,322 / 4,096 |

The console's and the desktop client's final state equalled the server's both times. EE heap
high-water 12,444 of 524,288, main stack at most 10,320 of 131,072, scene arena 19,104, IOP free
1,191,936. Server step 25 to 28 us on average, worst 639 us. Pictures of the town, a dialogue, the
bag, the vault, a turn, an absent player and the ending were looked at.

## Not done and limits

- No prediction of one's own walking (optional in the task).
- The second body is found by the template's entity ID. `netplay_rpg_server` and the desktop client
  have no `--actor`; `NETWORK.CFG actor=` changes only the console's, so it is of use only against a
  server built with the same ID.
- Messages that said "you" in single player now stand for the party ("YOU DEAL 3").
- A co-op export was written but not booted. The editor's export dialog was not tried.
- A dropped console client may be refused as full for about 2 s (it gives up after 3 s of silence,
  the server frees the seat after 5 s) and retries on Start.
- Human play, pads, two computers and hardware: not tried.

## Contract text to add

**C23, change.** In "Feature", replace "needs `3d`" with "needs no other feature", and the source
list with: `ps2/net/*.c`, `net/src/{codec,window,session,netgame,netparty,netplay,netconfig}.c`, and
with `3d` also `netarena,predict,interpolate,lagcomp`. In "Client", replace the first sentence with:
"A build with the feature is a client of one game: the arena (C23) when the startup scene has
first-person players, and otherwise the party game (C24); it has no offline play." and "only views
run and scene changes are not followed" with "only views run; the party client follows the server's
scene changes and the arena client does not".

**C24 Network party game (new).** Two players of a 2D top-down game on a dedicated server
(`p2e/netparty.h`, wire kind 9, fingerprint FNV-1a-64 of `MERCURY-PARTY-1` and the PAK content
hash). The server alone runs rules behaviours; a client sends INPUT and runs only `.view`
behaviours. A scene has at most 512 entities, and every scene with a 2D player has a second one
with the ID `52b0000000000002`, disabled as authored. Rules tell a party from single player by
`var[31]` (`P2E_PARTY_VAR`: 0, or 4 plus a bit for each seat taken); `var[30]`
(`P2E_PARTY_LEAD_VAR`) is who holds the menu, talk or turn. A snapshot carries variables 0 to 31,
items, stages, equipment, dialogue, menu focus, enabled bits, up to 48 moved entities and the four
newest sounds, numbered. A seat silent for 5 s is free; with nobody seated no tick passes. Nothing
is saved. `p2e_actor_menu_update`, `p2e_actor_inside` and `P2eWorld.follow` are the runtime's part.

## How to check

```powershell
cmake --build build --config Release
ctest --test-dir build -C Release
build/Release/p2e_netparty_tests.exe            # prints each game, its checkpoints and bytes per second
node tools/emulator/pcsx2-instance.mjs setup
node tests/emulator/network.mjs build/Release/p2cook.exe build/Release/netplay_arena_server.exe build/editor/Release/netplay_arena_desktop.exe build/Release/netplay_rpg_server.exe build/editor/Release/netplay_rpg_desktop.exe
```
