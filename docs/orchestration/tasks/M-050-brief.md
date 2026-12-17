# M-050 Network co-op role-playing slice

Read `AGENTS.md`, `docs/NETWORK_PROTOCOL.md`, `docs/MULTIPLAYER.md`, contracts C3/C5, C14 and C23
in `docs/INTERFACE_CONTRACTS.md`, `runtime/net/` (session, netgame for the 2D pair, netarena
for rules and views), `runtime/ps2/net/`, `tools/netplay/`, the role-playing template in
`tools/asset_cooker/` with `samples/rpg/` and `tests/unit/rpg/`, the game data calls (items,
quests, dialogue), `tests/emulator/network.mjs` and `rpg.mjs`, records R-060, R-071 and R-072 in
`docs/orchestration/TEST_RESULTS.md`, and D-029, D-034 and D-035 in `DECISIONS.md`.

Goal: two players play the role-playing sample, The Quiet Bell, together against a dedicated
server, from the start to its end.

## What it needs

- The server alone decides everything: movement, enemies, both combat rule sets (real time and
  turn based), loot and items, quests, dialogue and the move between the village and the
  dungeon. A client sends input and shows what it is told.
- The client is told what it needs to show: both players, enemies and other things that move or
  appear and disappear, text on screen, the inventory, quest state and sounds. Every message is
  bounded and a lost one must not leave a client wrong for good.
- State your rules, and keep them simple: who speaks in a dialogue and what the other player
  sees meanwhile, whose turn it is in turn-based combat, how items and quests are shared, what
  happens when the party changes scene, when one player is down.
- **Reconnect policy**, stated and tested: a player who drops is not lost from the game, the
  match goes on by a stated rule, and the same or a new client takes the seat again and gets the
  whole current state.
- The server is host only. A PS2 client uses the `network` feature of C23, extended to this 2D
  game. Prediction is welcome for one's own walking if it is cheap to add; it is not required.
- Saving: a network game need not save. Say what the menu does instead.

## Rules

- The single-player role-playing sample behaves as before: its replay test and `rpg.mjs` give
  the same lines. The arena and the two-player 2D netgame still work.
- A build without the `network` feature links none of the client code.
- No allocation at run time. Every queue, message and history has a bound and a failure path.
- The frame never waits on the network. A SIF server takes one request at a time: never call one
  from two EE threads (D-029).
- You may change the wire contract (a new message kind, or a new version if old messages
  change): update the codec tests, golden bytes and the document. The datagram limit of 1200
  bytes stays.

## You own

- `runtime/common/**`, `runtime/net/**`, `runtime/ps2/**`, `tools/netplay/**`
- `tools/asset_cooker/**`, `samples/rpg/**` and `editor/**` as far as this needs
- `CMakeLists.txt`, `tests/**`
- `docs/MULTIPLAYER.md`, `docs/NETWORK_PROTOCOL.md`, `docs/TESTING.md`, `docs/MEMORY_BUDGETS.md`,
  `docs/GAMEPLAY.md`, `docs/TUTORIALS.md`
- `docs/orchestration/tasks/M-050-progress.md`

Do not edit the other records in `docs/orchestration/`, the contracts, README, CHANGELOG or the
website. Write the contract text you would add or change into your report.

## Acceptance

1. CTest, over an in-process link with delay, loss, duplication and reordering: two scripted
   players finish the game under both combat rule sets; their views agree with the server at
   checkpoints; a disconnect and reconnect in the village, in a fight and in a dialogue; a scene
   change with a lossy link. Report bytes per second per client.
2. PCSX2, in `tests/emulator/network.mjs` or a new check added to `suite.ps1`: the PS2 build
   plays with a scripted desktop client against the server to the end, ending in the server's
   state; no late frame outside a stated scene load; EE and IOP memory recorded. Look at
   pictures.
3. MSVC Release without warnings; CTest and ASan clean.
4. If you change the shared runtime, run `tests/emulator/suite.ps1` once on your finished code
   (about an hour, a new `-OutDir`) and report each step.

## Notes

- `network.mjs` needs this computer's private LAN address and turns the private emulator's
  Ethernet adapter on for its own runs; `suite.ps1` keeps it off otherwise. Do not change
  firewall or adapter settings of this computer; if a prompt or a setting outside your worktree
  is needed, stop and report it. Never write this computer's address into a committed file.
- Use only this worktree's private PCSX2 instance and restore any setting you change.
- Nothing here is proven on hardware, and the report says so.
- `E:` has about 6 GB free. One build tree of each kind, inside your worktree; remove your own
  output folders you no longer need, and nothing outside your worktree. If the disk runs below
  2 GB, stop and report. Do not search `runtime/ps2/build` recursively.

## Report

Commit on your branch as you go; keep `M-050-progress.md` current (done, next, uncommitted, how
to check). It ends as your report: commits, commands run, actual results, what is not done. If
you run short of usage, say exactly where each part stands.
