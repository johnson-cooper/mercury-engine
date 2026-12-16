# M-028 independent review of M-012 (headless two-player server)

Review `4784fda` against its parent, `tasks/M-012-brief.md`, `docs/NETWORK_PROTOCOL.md`
(including D-019 input gap rules) and `tasks/M-012-progress.md`. Read AGENTS.md first.

Look hardest at what a hostile or broken peer can do on the wire:

- Session send and delivery: endpoint, session, phase, direction, ACK-head and receive-window
  checks before any state change; sequence wrap on both sides; idle refresh only for accepted
  packets; no behaviour change to the existing handshake.
- Command queues: tick window modulo 2^32, first-command-wins, bounds, a slot reused after
  expiry keeping no old input, edges and D-019 gap filling.
- Client: stale or mismatched snapshots, history handling when the tick clock is reset.
- Programs: unbounded loops, waits and option parsing; failure paths.
- Tests: whether they would catch removal of the checks above. Try a few one-line mutations.

The report states a fixed command lead that stops working at about 133 ms round trip. Say
whether that is within the brief and what the smallest sound fix would be; do not write it.

Edit no engine, test or shared-record files. No emulator, PCSX2 MCP or WSL. Serial builds
(`--parallel 1`). Commit `tasks/M-028-progress.md` with the pin, reproduction steps, results,
findings ranked by severity and a disposition. Report with worker_done.
