# M-048 PS2 network client

Read `AGENTS.md`, `docs/NETWORK_PROTOCOL.md`, `docs/MULTIPLAYER.md` (the first-person arena),
`runtime/net/` (codec, session, netgame, netarena, the desktop `udp.c`), `tools/netplay/arena_*`,
the Ethernet probe (`runtime/ps2/netprobe*`, `tests/emulator/netprobe.mjs`) with records R-013
and R-021 in `docs/orchestration/TEST_RESULTS.md`, D-029 in `DECISIONS.md`, and how features are
chosen in `tools/asset_cooker/` and `runtime/ps2/ee/p2e_features.h`.

Goal: a PS2 build of the arena joins the existing dedicated server as one of its two players, over
the console's Ethernet adapter (PCSX2's emulated one here). The server stays authoritative and the
wire protocol stays as it is. Prediction and lag compensation are M-049, not this task.

## What it needs
- A `network` feature. **Off by default, also in new projects**: it costs memory most games do
  not need. Off, nothing of lwIP or the network modules is linked or loaded, and other games'
  builds are as before. It is a platform capability like saving, not a content requirement:
  decide what that means for the PAK and the export check, and say so in your report.
- A PS2 UDP transport behind `p2e/udp.h`, EE lwIP with the PS2SDK network modules (embedded as the
  other IOP modules are).
- Network configuration the player can change without rebuilding the game, for example a small
  text file beside the PAK: server address and port, DHCP or a fixed address. A missing or bad
  file is a message on screen, never a hang or a crash. Say what the export includes.
- The client: connect, handshake, send held input at 60 Hz, apply snapshots, run the views, draw
  with the console renderer, play its sounds.
- The frame never waits on the network. Every queue and buffer is bounded; malformed, oversized
  and unexpected datagrams are dropped by the existing codec and session rules.
- What the player sees: getting an address, connecting, waiting for the other player, playing,
  server gone, rejected (wrong content), no adapter or no link. A lost link is noticed and said;
  there is a way to try again from the pad.
- One SIF server takes one request at a time: never call one from two EE threads (D-029). Printed
  lines can wait on file reads.

## You own
- `runtime/net/**`, `runtime/ps2/**`, `tools/netplay/**`
- `runtime/common/**`, `editor/**`, `tools/asset_cooker/**` only as far as this needs
- `CMakeLists.txt`, `tests/**`
- `docs/MULTIPLAYER.md`, `docs/NETWORK_PROTOCOL.md`, `docs/TESTING.md`, `docs/MEMORY_BUDGETS.md`,
  `docs/TUTORIALS.md`, `docs/GAMEPLAY.md`
- `docs/orchestration/tasks/M-048-progress.md`

Do not edit the other records in `docs/orchestration/`, the contracts, README, CHANGELOG or the
website. Write the contract section you would add (`C23`) into your report.

## Acceptance
1. CTest for everything that can be tested on a computer: configuration parsing, feature
   selection, the transport-independent client states, and the same client logic against the
   server over an impaired in-process link.
2. PCSX2, a new check added to `tests/emulator/suite.ps1`: the dedicated server on this
   computer, the PS2 build as one player by injected input (the other a scripted desktop client or
   a drone), a match to its result; the console's final score and state compared with the
   server's; a run with datagrams dropped; server stopped mid-match; wrong content rejected;
   no late frame while connected; frame time, EE memory and IOP free memory recorded (emulator
   figures). Look at pictures of the console.
3. The network-off build of every existing check is unchanged; the default ELF size before and
   after.
4. MSVC Release without warnings; CTest and ASan clean.
5. Documentation: how to run the server, set up the console's network file and the PCSX2 setting.
6. The build changes: run `tests/emulator/suite.ps1` once on your finished code (about 40
   minutes, a new `-OutDir`) and report each step.

## Notes
- The probe needed this computer's private LAN address: PCSX2's Sockets backend and a server
  bound to it. Do not change firewall or adapter settings of this computer; if a prompt or a
  setting outside your worktree is needed, stop and report it. Never write this computer's
  address into a committed file.
- Restore any private PCSX2 setting you change. Use only this worktree's private instance.
- Nothing here is proven on hardware: a console with an adapter is needed, and the report says so.
- `E:` has about 9 GB free. One build tree of each kind, inside your worktree; remove your own
  output folders you no longer need, and nothing outside your worktree. Do not search
  `runtime/ps2/build` recursively.

## Report
Commit on your branch as you go; keep `M-048-progress.md` current (done, next, uncommitted, how to
check). It ends as your report: commits, commands run, actual results, what is not done.
