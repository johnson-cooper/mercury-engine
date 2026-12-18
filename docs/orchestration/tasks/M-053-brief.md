# M-053 and M-054 The console's network cost and silences

Read `AGENTS.md`, `docs/orchestration/HANDOFF.md`, the M-053 and M-054 entries in `TASKS.md`,
records R-074 to R-076 and R-079 in `TEST_RESULTS.md`, D-029, D-037, D-038, `docs/MULTIPLAYER.md`,
`docs/NETWORK_PROTOCOL.md`, `runtime/net/src/predict.c`, `netarena.c`, `runtime/ps2/net/`,
`tests/emulator/network.mjs` (its P2E_NETWORK_SOAK mode) and `tools/netplay/`.

Two open faults of the PS2 arena client in PCSX2, in this order:

## 1. M-053: bounded prediction replay

The arena client replays the commands the server has not yet answered; in the long run it took up
to 14 ms of a 16.7 ms frame (racing's replay is 0.5 ms). Acceptance (from TASKS): the replay cannot
take more than a stated share of a frame (draft 6 ms) however many commands are unanswered, in the
worst stretches of the long run, with correction figures before and after. Options to weigh and
record in D-041 (propose text; the coordinator writes it): a cap on steps per frame with the rest
carried to the next frames or collapsed into one larger step; a cheaper collision query during replay;
snapping when the debt is above a bound. The server stays authoritative; a cap must not make the
client disagree with the server for longer than a stated time. Measure first (before figures), then
change, then measure the same stretches again.

## 2. M-054: the console receives nothing for seconds

In one of two 30-minute arena runs the console twice received nothing for 5 to 11 s. M-052 changed
the music reader priority since (the network driver's priority was not measured). First repeat the
long arena run on current code (`P2E_NETWORK_ONLY=arena P2E_NETWORK_SOAK=30 node tests/emulator/network.mjs ...`,
note its output folder in your progress file). If the silence returns: count datagrams at the EE
socket and where they reach the emulated adapter (host side), and state the cause with that
evidence; fix it if it is the engine's (IOP thread priorities in `runtime/ps2/`, the driver's
buffering, the poll rate). If it does not return in two runs, say so with the number of frames and
leave the task open as "not reproduced" rather than declaring it fixed.

## Rules

- Ownership: `runtime/net`, `runtime/ps2/net`, `runtime/ps2/iop` only if the evidence points there,
  `tests/emulator/network*`, `tools/netplay`, docs MULTIPLAYER, NETWORK_PROTOCOL, TESTING,
  BENCHMARKS, MEMORY_BUDGETS. Do not edit the shared records or contracts; put proposed text in
  `tasks/M-053-progress.md` (kept in your branch, committed each step; it ends as your report with
  exact commands and results, what was not run and what is not proven).
- Use only this worktree's private PCSX2 (`node tools/emulator/pcsx2-instance.mjs`); never the shared
  one, never ports 21512 or 28011, never kill by name. Do not change the host's firewall or adapter
  settings; do not commit this computer's LAN address (the pictures and logs show it).
- Verification: CTest, ASan for the net tests, `hostile.mjs`, a 5-minute `soak.mjs`, PCSX2
  `network.mjs` all cases. Run `suite.ps1` only if you change anything under `runtime/` other than
  `runtime/net` and `runtime/ps2/net` (an IOP change counts). Stop and report if free disk on `E:`
  falls below 4 GB. The host may be short of memory when other builds run: build with `--parallel 2`.
