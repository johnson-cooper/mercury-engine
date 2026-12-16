# M-030 command lead that follows the round trip

Read AGENTS.md, `docs/NETWORK_PROTOCOL.md`, D-019 in `docs/orchestration/DECISIONS.md`,
`p2e/netgame.h`, `p2e/session.h`, and "Fixed command lead" in `tasks/M-028-progress.md`.
Start from the integration commit named at dispatch.

## Problem

The client aims its commands a fixed `P2E_NETGAME_LEAD` (6 ticks) past the newest snapshot and
measures no round trip. At four ticks each way (about 133 ms RTT) every command arrives old and
is dropped, so a player cannot move.

## Task

Make the client's lead follow the measured round trip.

- Measure in simulation ticks, without a clock: the caller already runs the client at 60 Hz.
  Acknowledgements the session layer has validated are the intended source. Keep any
  send history in bounded, caller-owned storage.
- Bound the lead at both ends. State the largest round trip supported; 500 ms must be inside it.
  Beyond it, behaviour stays defined and the counters show why commands are dropped.
- A round trip that shrinks must not leave the client aiming past the server's window.
- Resyncs keep command history consistent, as the M-028 fix does.
- No change to the wire format, the server's 32-tick window, D-019 or the server's simulation.
  If you find one of these has to change, stop and ask.

## Acceptance

- In-process tests with constant one-way delays covering 0 to at least 500 ms RTT: after a stated
  settling time, at least 99 percent of each slot's ticks apply a command of their own with no
  loss. A step up and a step down in delay both recover within a stated time.
- With jitter, 10 percent loss, duplication and reordering: no worse than today at low delay, and
  two runs with one seed give one trace.
- The existing net tests and the loopback netplay CTest pass unchanged in meaning.
- MSVC Release without warnings, full CTest, the net tests under ASan, strict GCC C99 for
  `runtime/net/` if a GCC is available (say which). Offline targets still link no network code.
- State the added bytes per client.

## Ownership

`runtime/net/**`, `tools/netplay/**`, `tests/unit/net/**`, network lines of `CMakeLists.txt`, and
`tasks/M-030-progress.md`. Do not edit other shared records. No PCSX2 is needed. A delay option in
`tools/netplay/client.c` is welcome if it stays small, for trying this by hand in M-026.
