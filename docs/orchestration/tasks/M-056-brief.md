# M-056 Network racing

Read `AGENTS.md`, `MERCURY_ENGINE_MASTER_PROMPT.md` (multiplayer and racing paragraphs),
`docs/MULTIPLAYER.md`, `docs/NETWORK_PROTOCOL.md`, contracts C14, C22, C23 and C24 in
`docs/INTERFACE_CONTRACTS.md`, `runtime/net/` (especially `netmatch`, `netarena`, `netplay`,
`predict`, `interpolate`), `runtime/ps2/net/`, the vehicle and track code (`git grep -l Vehicle
runtime`), `samples/racing/`, the racing template in `tools/asset_cooker/`, `tools/netplay/`,
`tests/unit/net/`, `tests/emulator/network.mjs` and `racing.mjs`, records R-070 to R-076 in
`docs/orchestration/TEST_RESULTS.md`, and D-029, D-032, D-033, D-035, D-039 in `DECISIONS.md`.

Goal: two to four players race the Racing template (*Sunspur Circuit*) through the dedicated
server, under the lifecycle M-055 built (ready check, countdown, race, results, next track).
Work in the order below and commit each step working.

## Acceptance

1. **A racing server profile** (`netplay_racing_server`, in `tools/netplay`, same flags and
   configuration file as the arena server where they apply; a new `P2eNetPlayGame` profile in
   `runtime/net`, next to the arena and co-op ones). The server alone decides positions, laps,
   checkpoints, finish order and results; clients send only controls (throttle, brake, steer,
   handbrake) through the existing INPUT path. Computer drivers fill empty seats only if the
   server is told to (`ai`, 0 to 3, a configuration key), and are the server's.
2. **State on the wire**: each vehicle's position, heading, velocity and race progress (lap,
   next checkpoint, position, finish time) in the snapshot, within the 1200-byte datagram and
   the existing codec rules (golden bytes, codec tests, `NETWORK_PROTOCOL.md`, a stated version
   decision; the arena's fingerprint rule applies: another game's peer is refused at the
   handshake). Say what you send per second and why it is enough.
3. **Prediction and interpolation under a stated policy** (D-032, C22): the client predicts its
   own car from the commands the server has not applied, with the same fixed 1/60 s step as the
   server, and reconciles; other cars are drawn between snapshots a stated short delay behind.
   Collisions between cars are the server's: say what the local player sees when it is hit by a
   car it was not predicting, and keep the correction small or hidden. Prediction history and
   replay are bounded; **measure the worst frame cost of a replay on the PS2 client** (M-053 is
   open for the arena at up to 14 ms of 16.7) and keep racing under 8 ms, or say why not.
4. **The lifecycle of M-055 starts and ends the race**: ready check, countdown (cars held, no
   control), go, finish of the first car then a stated time for the rest (or the time limit),
   results shown to every client, then the next track in the rotation or the same one. Leaves and
   rejoins in every state follow the rules M-055 stated; a car whose player left in a race is
   stated (parked and out, or computer-driven) and tested.
5. **The template**: the Racing template needs a networked mode (a second scene or a flag, your
   choice, stated) with the HUD showing lap, position of N, the lifecycle line and results.
   Single-player racing is unchanged and `racing.mjs` still passes.
6. **Clients**: the desktop client (a new `racing_desktop` or the arena's client generalised;
   choose the smaller change), a scripted bot (`racing_bot`, drives the track points or a replayed
   input), and the PS2 client in `runtime/ps2/net` (the Network feature with vehicles, no
   arena-only code linked when the game is racing).
7. **Tests**: unit tests of the profile and codec (failing before the code), a CTest of a
   scripted race with leaves and rejoins over the impaired in-process link, ASan, `hostile.mjs`
   extended to the racing server, a 5-minute `soak.mjs` run with the racing server added.
8. **PCSX2**: the PS2 client finishes a race of three laps against scripted rivals (a desktop
   client and bots) over an impaired link (delay, jitter and loss as `network.mjs` does for the
   arena), then a second race on the next track entry or the same track, 0 late frames outside a
   scene load, heap and stack not growing, the console's finishing position agreeing with the
   server's results. Add it to `network.mjs` as its own case (`P2E_NETWORK_ONLY=race`).
9. MSVC Release without warnings; CTest and ASan clean; PS2 build without warnings; PS2 memory
   within the budgets in `docs/MEMORY_BUDGETS.md` (update the numbers). Run
   `tests/emulator/suite.ps1` once on your finished code (new `-OutDir`, about an hour) only if
   you change anything under `runtime/` other than `runtime/net` and `runtime/ps2/net`; the
   vehicle step itself must not change (a change to it is a decision for the coordinator).

## Rules

- Ownership: `runtime/net`, `runtime/ps2/net`, `tools/netplay`, `samples/racing`, the racing part
  of `tools/asset_cooker/`, `tests`, `CMakeLists.txt`, and the docs MULTIPLAYER,
  NETWORK_PROTOCOL, TESTING, BENCHMARKS, MEMORY_BUDGETS. Do not edit the shared records or
  contracts: put proposed contract, changelog and known-issues text in your progress file.
- Never change the host computer's firewall or adapter settings. Never commit this machine's LAN
  address (pictures and logs of network runs show it; keep them in ignored folders).
- Use only this worktree's private PCSX2 (`node tools/emulator/pcsx2-instance.mjs`), never the
  shared one, never ports 21512 or 28011, never kill by name. Note long-run output folders in
  your progress file.
- Stop and report if free disk on `E:` falls below 4 GB.
- Out of scope: teams, listen servers, a lobby browser, rubber banding, items, split screen,
  authentication.
- Keep `tasks/M-056-progress.md` in your branch, committed with each step: done, next,
  uncommitted, how to check. It ends as your report: commit list, exact commands, actual
  results, what was not run, and what is not proven (emulator is not a console; nobody has
  played it).
