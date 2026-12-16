# M-034 report

Base `9cd07c7`. Code at `b076d94` on `johnson-cooper/mercury-arena`.

## Implementation

Foundry Circuit is available from `p2cook new <folder> <name> arena` and the editor's
**Arena shooter (sample)** option. The template generates a covered room with a raised
deck, two pickups, three distinct drones, and original textures and effects. The 60 Hz
script runs a four-side match to five kills. Arc is hitscan and Pulse uses eight pooled
charges with swept collision and a limited supply. Bots patrol and path toward remembered
targets after losing sight. The result overlay restarts on Start.

Added `p2e_place_fps_player` to `p2e/game.h` so respawn sets the eye and facing together.
The template uses it to face the room from a spawn chosen for clearance from live fighters.
The desktop input adapter exposes both pad shoulders and maps F to R1 in first-person
preview. No file formats changed.

## Reproducible checks

- `cmake --build build --config Release --parallel 4` completed with zero warnings
  in `build/arena-release-verified.log`. The build reused the integration checkout's
  pre-fetched CMake dependency directory.
- `ctest --test-dir build -C Release --parallel 4 --output-on-failure` passed 29/29.
  See `build/arena-ctest-verified.log` and `build/Testing/Temporary/LastTest.log`.
  The arena host check verifies the result overlay and restart with a reset score and full health.
  The compiler test loads the template script through the editor's bundled compiler.
- `node tests/emulator/arena.mjs ./build/Release/p2cook.exe` passed in this worktree's
  private NTSC PCSX2 instance. The host and PS2 ran 616 steps with the same quantized pad
  input hash. The route check follows a living bot around the wall end until it has clear
  sight within six metres of the player. Logs are `build/arena-emu-verified.log` and
  `build/arena-emu-8gkxIk/run.log`. The arena check is registered in the emulator suite.
- `ps2build build --toolchain gcc` passed with zero warnings for the replay and for the
  production stage under `build/arena-ps2-release/`, using the repository's staged YAML
  and generated template scripts. The production ELF booted in the same private PCSX2
  instance and rendered the arena. It is now stopped.

The matching host and PS2 result line was

```text
P2E arena result score=5:0:1:1 winner=1 arc=3 pulse=2 deaths=1 respawns=1 around=1 dropped=0 input=bbcb9a4b
```

## PCSX2 timings

Present-to-present work excludes VSync, using the engine profiler's definition. The update
time includes the injected input driver. The active subset requires all three bots alive and
at least one projectile in flight. Up to three projectiles were in flight at once.

| Sample | Presents | Update avg / worst | Work avg / worst | Late |
|---|---:|---:|---:|---:|
| Match | 615 | 0.303 / 0.704 ms | 1.432 / 3.505 ms | 0 |
| Active | 140 | 0.368 / 0.657 ms | 1.511 / 3.149 ms | 0 |

The active subset averaged 0.866 ms of renderer submission and 0.260 ms of graphics wait.
The run held the NTSC cadence and dropped zero simulation ticks.

## Reviewed screenshots

- `build/arena-desktop.png` shows the editor in Play with a drone in the reticle,
  central cover, HP 100, the Arc readout and the four-side scoreboard. The status bar
  reports four loaded behaviours.
- `build/arena-pcsx2.png` shows the uninstrumented PS2 build in the spectator view during
  the respawn delay. Two drones, the divider, the raised deck and both glowing ammo pickups
  are visible with the live score and the reboot message.

## Handoff

Independent review and integration remain with the coordinator. The branch has local build
artifacts only under ignored build paths. The isolated worker checkout's orchestration
checker still flags the worker branch and path missing from the inherited shared records
and the code ahead of `d61292c`. The coordinator owns those records. Console validation
remains pending.
