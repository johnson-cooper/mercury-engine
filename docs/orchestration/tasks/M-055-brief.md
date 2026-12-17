# M-055 Match lifecycle, lobby and server configuration

Read `AGENTS.md`, `MERCURY_ENGINE_MASTER_PROMPT.md` section 10 (the multiplayer paragraphs),
`docs/MULTIPLAYER.md`, `docs/NETWORK_PROTOCOL.md`, contracts C14, C23 and C24 in
`docs/INTERFACE_CONTRACTS.md`, `runtime/net/`, `runtime/ps2/net/`, `tools/netplay/`,
`samples/arena/`, `tests/unit/net/`, `tests/emulator/network.mjs`, `tools/netplay/soak.mjs` and
`hostile.mjs`, records R-071 to R-074 in `docs/orchestration/TEST_RESULTS.md`, and D-034 to D-038
in `DECISIONS.md`.

Goal: today a match starts when the seats are full and a server is stopped to start another. The
specification asks for lobby, join and leave, ready, match state, spawn, score, map rotation,
reconnect policy, server configuration, logs and bandwidth metrics. Build that for the arena, in
a form the racing game can reuse (M-056), without breaking the co-op role-playing game.

## Acceptance

1. **A match lifecycle owned by the server and independent of the game's rules**: waiting for
   players, ready check, countdown, playing, results, then the next match (same map or the next
   in a rotation). Define it once in `runtime/net` (a small bounded state machine with its own
   unit tests) so another game can use it; the arena is its first user. Every client can tell the
   state and, where useful, the time left, from what the server already sends or from a bounded
   addition to it.
2. **Ready by an ordinary button** (the pad's Start or Cross on a console, the equivalent on the
   desktop), carried by the existing input path. Prefer no wire change. If one is needed, it
   follows the rules of the wire contract: codec tests, golden bytes, `NETWORK_PROTOCOL.md`, and
   a version decision that you state; the datagram limit of 1200 bytes stays.
3. **Join, leave and reconnect during every state**, stated and tested: a player who leaves
   during the countdown stops it; one who leaves while playing keeps the seat for the existing
   timeout and then frees it; a join between matches takes the seat for the next; what a late
   joiner gets during a match is stated (join in progress with a fresh body, or wait), and it
   must not change the other players' state.
4. **Map rotation**: a list of one or more of the cooked PAK's scenes that are arena maps, in
   order, the match's score or time limit, results shown to every client, then the next map; a
   single entry repeats. The scene change reaches desktop and PS2 clients as a scene change does
   today (D-034). Scores reset per match and the results are the server's.
5. **A server configuration file** (text, `key=value`, size-capped, parsed with bounds like
   `NETWORK.CFG`) that replaces the long command line for a deployment: port and address, players,
   rotation, score and time limit, ready required or not, countdown length, join wait, log file,
   statistics interval, rejoin timeout. The command line still works and wins. A wrong file stops
   the server with a message that names the line. No path, command or script comes from the
   network or from the file's values; the server opens only the files named on its own command
   line or in its own config.
6. **A server log**, bounded in size (a cap with the oldest data given up, or rotating files),
   with timestamps: starts, joins, leaves, rejoins and why, match start and end with scores,
   rotation, and every N seconds p50/p95/p99 of the tick time, bandwidth each way in total and per
   client, datagrams lost or refused, the server's memory. No addresses of players in a form that
   would be committed: logs stay under ignored folders.
7. **The PS2 client shows the lifecycle** in PCSX2: waiting, press ready, countdown, playing,
   results, next map. At least three matches in a row across a rotation of two maps, with the
   console and a scripted desktop client plus bots, no late frame outside a scene load, heap and
   stack not growing. The scene change keeps D-034's behaviour.
8. **Desktop clients** show the same states.
9. **Tests**: unit tests of the state machine and the configuration parser, including bad input,
   failing before the code exists; CTest (a scripted multi-match with leaves and rejoins over the
   impaired in-process link, like `netparty`); ASan; `tools/netplay/hostile.mjs` passes against
   the new server; a 5-minute run of `soak.mjs` (or its successor) passes.
10. MSVC Release without warnings; CTest and ASan clean; the PS2 builds without warnings. Run
    `tests/emulator/suite.ps1` once on your finished code (a new `-OutDir`; about an hour) if you
    change anything under `runtime/` other than `runtime/net` and `runtime/ps2/net`.

## Rules

- Server-authoritative: a client's ready, name or any text is bounded input, never trusted for
  the match's result. Never expose an admin interface or a remote command.
- No allocation at run time. Every list, log and queue has a bound and a failure path.
- The co-op role-playing game keeps working: it has no rotation, and its ready check may be off
  by default. Its checks in `tests/emulator/network.mjs` still pass.
- The frame never waits on the network. A SIF server takes one request at a time (D-029).
- Teams, listen servers and a directory service are not in this task.
- Emulator results are not hardware results. Say what stays unproven.

## You own

- `runtime/net/**`, `runtime/ps2/net/**`, `tools/netplay/**`, `samples/arena/**` (rules and HUD),
  `tests/**`, `CMakeLists.txt`
- `runtime/common/**` and the editor's template for the arena only as far as the task needs
- `docs/MULTIPLAYER.md`, `docs/NETWORK_PROTOCOL.md`, `docs/TESTING.md`, `docs/BENCHMARKS.md`
- `docs/orchestration/tasks/M-055-progress.md`

Do not edit the other records in `docs/orchestration/`, the contracts, README, CHANGELOG or the
website. Write the contract text you would add or change, and the changelog and known-issue text,
into your report.

## Notes

- `network.mjs` needs this computer's private LAN address and turns the private emulator's
  Ethernet adapter on for its own runs; `suite.ps1` keeps it off otherwise. Do not change firewall
  or adapter settings of this computer; if a prompt or a setting outside your worktree is needed,
  stop and report it. Never write this computer's address into a committed file.
- Use only this worktree's private PCSX2 instance and restore any setting you change.
- PS2Build is the only PS2 build system; CMake is for desktop and host tools.
- **Disk:** `E:` had 16 GB free on 2026-12-17. One Release tree. For the sanitizer build only the
  targets you need, and remove that tree when done. Keep logs small. Remove your own output
  folders you no longer need, and nothing outside your worktree. If the disk runs below 4 GB,
  stop and report. Do not search `runtime/ps2/build` recursively.

## Report

Commit on your branch as you go; keep `M-055-progress.md` current (done, next, uncommitted, how
to check, and the output folder of a long run before you start it). It ends as your report:
commits, commands run, actual results, what is not done. If you run short of usage, say exactly
where each part stands.
