# M-051 Network stress and impairment

Read `AGENTS.md`, `docs/NETWORK_PROTOCOL.md`, `docs/MULTIPLAYER.md`, contracts C3/C5, C14, C23
and C24 in `docs/INTERFACE_CONTRACTS.md`, `runtime/net/`, `runtime/ps2/net/`, `tools/netplay/`,
`tests/unit/net/`, `tests/emulator/network.mjs` with its drivers, records R-071 to R-073 in
`docs/orchestration/TEST_RESULTS.md`, and D-029 and D-034 to D-036 in `DECISIONS.md`.

Goal: show what the two networked games (arena, co-op role-playing) do over a long, bad session,
and fix what breaks. Short matches are already proven (R-072, R-073); do not repeat them.

## Acceptance

1. **A 30-minute session on the desktop for each game**, the real dedicated server and scripted
   clients over UDP through an impairment relay that adds delay, jitter, loss, reordering and
   duplication (state the figures used; change them during the run, including a few seconds of
   total loss). During it: clients disconnect and rejoin, clients vanish without a word, the
   server is stopped and started again, matches end and new ones begin, and the co-op game
   changes map. Every client ends each stretch agreeing with its server, or in a stated state
   that says why not and recovers by a stated action. The two games may run at the same time.
2. **Malformed and hostile traffic** at a running server, while real players play: random,
   truncated and oversized datagrams, damaged and truncated copies of real ones, wrong and old
   sessions, replays, out-of-order and far-future sequences and ticks, and many HELLOs from many
   ports. The server does not crash, hang or grow, the seated players play on, and an honest
   client can still join when a seat is free. Run this against a server built with the address
   sanitizer too. Test only your own servers on this computer.
3. **A 30-minute run with the PS2 client in PCSX2** for at least one game, through the relay
   with the same impairments, including a server restart and, for co-op, map changes. No late
   frame outside a scene load; EE heap, main stack, scene memory and IOP free recorded over the
   run and not growing.
4. **Figures recorded:** p50, p95 and p99 of the server's tick time and of the PS2 client's frame
   work, bandwidth each way per client, and server process memory at the start, middle and end.
5. Every fault found is fixed with a test that fails before the fix, or written down with what
   was tried. A limit that is by design is stated, not hidden.
6. MSVC Release without warnings; CTest and ASan clean. If you change the shared runtime outside
   `runtime/net`, run `tests/emulator/suite.ps1` once on your finished code (a new `-OutDir`).

## Rules

- The long runs are repeatable commands with their settings in the repository (a script under
  `tests/` or `tools/netplay/`), not part of the default suite. A short version may join CTest if
  it stays under a minute.
- No allocation at run time. Every queue, message and history has a bound and a failure path.
- The frame never waits on the network. A SIF server takes one request at a time: never call one
  from two EE threads (D-029).
- A change to the wire contract needs codec tests, golden bytes and the document. The datagram
  limit of 1200 bytes stays.
- `sectors.mjs` can show one late frame by timing phase (M-052). That is not yours; if it fails
  that way in a suite run, report it and go on.

## You own

- `runtime/net/**`, `runtime/ps2/net/**`, `tools/netplay/**`, `tests/**`, `CMakeLists.txt`
- `runtime/common/**`, `runtime/ps2/ee/**` and `samples/**` only as far as a fault found needs
- `docs/MULTIPLAYER.md`, `docs/NETWORK_PROTOCOL.md`, `docs/TESTING.md`, `docs/BENCHMARKS.md`,
  `docs/MEMORY_BUDGETS.md`
- `docs/orchestration/tasks/M-051-progress.md`

Do not edit the other records in `docs/orchestration/`, the contracts, README, CHANGELOG or the
website. Write the contract text you would add or change into your report.

## Notes

- `network.mjs` needs this computer's private LAN address and turns the private emulator's
  Ethernet adapter on for its own runs; `suite.ps1` keeps it off otherwise. Do not change
  firewall or adapter settings of this computer; if a prompt or a setting outside your worktree
  is needed, stop and report it. Never write this computer's address into a committed file.
- Use only this worktree's private PCSX2 instance and restore any setting you change.
- Nothing here is proven on hardware, and the report says so.
- **Disk:** `E:` has about 4 GB free. One Release tree. For the sanitizer build only the targets
  you need, and remove that tree when done. Keep logs small: a 30-minute run must not write more
  than a few tens of megabytes. Remove your own output folders you no longer need, and nothing
  outside your worktree. If the disk runs below 1.5 GB, stop and report. Do not search
  `runtime/ps2/build` recursively.

## Report

Commit on your branch as you go; keep `M-051-progress.md` current (done, next, uncommitted, how
to check, and the output folder of a long run before you start it). It ends as your report:
commits, commands run, actual results, what is not done. If you run short of usage, say exactly
where each part stands.
