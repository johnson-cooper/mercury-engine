# M-049 Deathmatch feel: prediction, interpolation, lag compensation, up to four players

Read `AGENTS.md`, `docs/NETWORK_PROTOCOL.md`, `docs/MULTIPLAYER.md`, contracts C14 and C23 in
`docs/INTERFACE_CONTRACTS.md`, `runtime/common/include/p2e/actors.h` and its users,
`runtime/net/`, `runtime/ps2/net/`, `tools/netplay/`, the hitscan and damage calls, the arena
template in `tools/asset_cooker/`, `tests/unit/net/`, `tests/emulator/network.mjs` with R-071 in
`docs/orchestration/TEST_RESULTS.md`, and D-029 and D-034 in `DECISIONS.md`.

Goal: an arena match that feels right over a real network, for two to four players.

## Steps, in this order, each committed working

1. **Prediction.** The client runs its own player's movement from the commands the server has
   not yet applied, with the same code and collision as the server, and reconciles with each
   snapshot. A correction is applied without a visible jump where it is small. The command
   history is bounded. Shooting, damage, pickups, score and every other rule stay the server's.
2. **Interpolation.** Other players, and the replicated entities that move, are drawn between
   snapshots, a stated short delay behind, not in 15 Hz steps. A teleport or respawn is not
   interpolated across.
3. **Lag compensation.** The server keeps a bounded history of where players and other
   shootable entities were, and judges a shot against what the shooter saw. The rewind is
   derived and limited by the server, not taken on trust from the client. State the limit. It
   never lets a shot pass a wall that stood between.
4. **Up to four players.** `p2e_actors` holds four, the arena template has four player actors
   (the unfilled ones absent or as the single-player game has them today), and the server,
   protocol, desktop client and PS2 client take 2 to 4. You may change the wire contract: give
   it a new version, refuse the old one cleanly, update the golden bytes and the document. The
   datagram limit of 1200 bytes stays. The two-actor 2D game may stay at two.

## Rules

- Offline single-player and every non-network game behave as before: the arena's single-player
  result line and the replay tests stay the same. A build without the `network` feature links
  none of the new client code.
- No allocation at run time. Every history and queue has a bound and a failure path.
- The frame never waits on the network. Prediction and interpolation costs on the EE are
  measured (emulator figures).
- A SIF server takes one request at a time: never call one from two EE threads (D-029).
- Malformed, late, duplicated and reordered datagrams are dropped by rules that are tested.

## You own

- `runtime/common/**`, `runtime/net/**`, `runtime/ps2/**`, `tools/netplay/**`
- `tools/asset_cooker/**` and `editor/**` as far as this needs
- `CMakeLists.txt`, `tests/**`
- `docs/MULTIPLAYER.md`, `docs/NETWORK_PROTOCOL.md`, `docs/TESTING.md`, `docs/MEMORY_BUDGETS.md`,
  `docs/GAMEPLAY.md`, `docs/TUTORIALS.md`
- `docs/orchestration/tasks/M-049-progress.md`

Do not edit the other records in `docs/orchestration/`, the contracts, README, CHANGELOG or the
website. Write the contract text you would add or change into your report.

## Acceptance

1. CTest, over an in-process link with stated delay, jitter, loss, duplication and reordering:
   predicted movement agrees with the server's after reconciliation; correction sizes are
   reported; other players move smoothly (state the measure); a shot that was on target in the
   shooter's view hits, one beyond the rewind limit or through a wall does not; 2, 3 and 4
   players finish a match, with bytes per second per client reported.
2. PCSX2: `tests/emulator/network.mjs` extended so that the console plays a predicted match to
   its result against desktop clients, with loss and delay, ending in the server's state; a
   match with more than two players; no late frame; prediction and interpolation cost, EE
   memory and IOP free memory recorded. Look at pictures.
3. MSVC Release without warnings; CTest and ASan clean.
4. This changes the shared runtime: run `tests/emulator/suite.ps1` once on your finished code
   (about an hour, a new `-OutDir`) and report each step.

## Notes

- `network.mjs` needs this computer's private LAN address and turns the private emulator's
  Ethernet adapter on for its own runs; `suite.ps1` keeps it off otherwise. Do not change
  firewall or adapter settings of this computer; if a prompt or a setting outside your worktree
  is needed, stop and report it. Never write this computer's address into a committed file.
- Use only this worktree's private PCSX2 instance and restore any setting you change.
- Nothing here is proven on hardware, and the report says so.
- `E:` has about 7 GB free. One build tree of each kind, inside your worktree; remove your own
  output folders you no longer need, and nothing outside your worktree. If the disk runs low,
  stop and report. Do not search `runtime/ps2/build` recursively.

## Report

Commit on your branch as you go; keep `M-049-progress.md` current (done, next, uncommitted, how
to check). It ends as your report: commits, commands run, actual results, what is not done. If
you run short of usage, a finished earlier step with its tests is worth more than an unfinished
later one: say exactly where each stands.
