# M-012 headless two-player server

Read AGENTS.md, both Mercury specifications, `docs/NETWORK_PROTOCOL.md`, `p2e/session.h`,
`p2e/actors.h` and the M-009 report. Start from the integration commit that holds accepted
M-009; the coordinator names it at dispatch.

Build the first authoritative slice: a dedicated server and two desktop clients on one machine
over real UDP on 127.0.0.1, with simulated loss. The server alone runs the simulation. Clients
send held input and apply snapshots. No prediction, interpolation or lag compensation yet.

## 1. Session layer first

`session.c` today accepts only HELLO, READY and ACK_ONLY, and its client ACK-head check
(`ack.newest >= next_sequence`) assumes at most five READY sends. Before any game logic:

- Add one send call per side that fills session, sequence and ACK for an established peer and
  advances the sequence only when the send succeeds. Apply the server's wrap-aware ACK-head
  rule to the client too.
- Deliver INPUT (server) and SNAPSHOT (client) to the caller only after endpoint, session,
  phase, direction, ACK-head and receive-window checks. Refresh the idle timer for them.
- Existing handshake tests must pass unchanged in behaviour.

## 2. Game layer

New `runtime/net/include/p2e/netgame.h` and `runtime/net/src/netgame.c`, no sockets, no
allocation, caller-owned fixed storage:

- Server: per slot, a bounded queue of commands for ticks from the next tick up to 31 ahead.
  The first valid command for a slot and tick wins. Older, duplicate or farther commands are
  dropped and counted. A missing command repeats the slot's last applied state for up to 15
  ticks, then is neutral (D-019); a held button must not re-press across a gap. Fixed 60 Hz step through
  `p2e_actors_step`; a snapshot every fourth tick. Serial comparison modulo 2^32.
- Client: an input history of four samples sent each tick; accept a snapshot only if its
  `next_tick` is newer than the last and its scene and actor IDs match the cooked scene.
- A disconnected or expired slot goes neutral and can be taken again. A scene change rebinds
  the actors, and clients see the new scene ID; scene switching on the client may simply stop
  with a clear status in this slice, if documented.
- Content fingerprint: FNV-1a-64 over `MERCURY-2D-1` and the PAK 6 content hash, as the
  protocol document states.

## 3. Programs

`tools/netplay/server.c` and `client.c`, host only, built by CMake, never by PS2Build. Options:
PAK path, address and port, `--loss <percent>` with `--seed`, tick limit, and for the client a
scripted input file or built-in pattern. Both print final tick, positions and counters.

## Acceptance

- Unit tests for the session additions and the game layer, driven by the in-process transport
  with seeded loss, duplication and reordering. Two runs with one seed give one trace.
- A CTest that starts the server and two client processes on loopback at 10 percent loss. Both
  clients end with the server's final actor positions. Report dropped and neutral counts.
- Offline PS2 and editor targets link no network code (show the symbol or target check).
- State sizes per slot and per server, and bytes per second each way.
- No capacity without a bound and a failure path. MSVC without warnings; strict GCC C99 for
  `runtime/net/`.

## Ownership

`runtime/net/**`, `tools/netplay/**`, `tests/unit/net/**`, network lines of `CMakeLists.txt`,
and `tasks/M-012-progress.md`. Ask before editing `runtime/common/**`, the protocol document
or any packet layout.

A visible, pad-driven desktop client is not part of this task; it is M-026.
