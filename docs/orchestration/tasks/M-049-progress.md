# M-049 progress and report

Worker: claude-sonnet-5-5, effort high. Base: 76670cc.

## Done

1. **Prediction** (856f391). Wire 2.0: version bytes, per-actor state a client can replay from, 1
   to 4 actors, 48 variables; a 1.0 HELLO is answered with a 1.0 REJECT. `p2e/predict.h` replays
   the unapplied commands with `p2e_actor_move`, history of 64 commands.
2. **Interpolation** (7a47550). `p2e/interpolate.h`: other actors and replicated entities drawn 8
   ticks (133 ms) behind the newest snapshot; not across a respawn, a teleport or a jump.
3. **Lag compensation** (bc43019). `p2e/lagcomp.h`. INPUT byte 5 (`view_lag`) says how far behind
   its tick the client was looking; the server holds it to [acknowledged snapshot - 16,
   acknowledged snapshot] and rewinds at most **30 ticks (500 ms)**. Only a person's rifle ray is
   compensated (`p2e_actor_hitscan`).
4. **Four players** (057fe0a). `p2e_actors` holds four; `p2e_actors_add` binds the third and
   fourth (first person only; the 2D game stays at two). The arena template has a third and
   fourth player, disabled like the guest. Server `--players 1..4`; `NETWORK.CFG` takes `actor3=`,
   `actor4=`. The projectile mailbox moved to variables 48 to 63, sides 2 and 3 to 29 to 46.
5. **Console measurement, documents** (b08593a, 4a52255). `tests/emulator/network.mjs` adds
   delay and jitter to its relay, plays four players and times the calls on the EE. In a match of
   three or four the first two players' score line no longer calls people "B" and "C".

## Results

All on this computer. **Nothing is proven on hardware**, and no match was played by a person: the
desktop and console players were scripted.

### Host (in-process link: 10% loss, 5% duplication, delay 3 ticks plus 0 to 3 jitter each way)

From `build\Release\p2e_netarena_tests.exe`.

| | player 0 | player 1 |
|---|---|---|
| Prediction against the server, median / 99th / max (units) | 0.000009 / 0.0724 / 0.122 | 0.000008 / 0.180 / 0.240 |
| Corrections of snapshots | 8 of 210, at most 0.122 | 20 of 204, at most 0.218 |
| Snapped / history overflow | 0 / 0 | 0 / 0 |

Smoothness measure: of the ticks in which the other player walked, the share in which the drawn
position did not move, and the largest step in walking steps. Interpolated: 4.3% and 3.0% still,
largest 1.68 and 1.50. Newest snapshot alone: 78.5% and 78.9% still. Without loss: none of 387 and
376 still, largest 1.47 and 1.50.

Lag compensation: with it 40 of 40 shots that were on target in the shooter's view hit (longest
rewind 21 ticks); without it 1 of 40. Server tests cover the claim's bounds, the 30-tick limit, a
teleport, a wall and a moving door (18 shots, 11 rewound).

Bytes per second per client (UDP payload, before loss):

| Players | Down | Up | Largest snapshot |
|---|---|---|---|
| 2 | 6,770 | about 4,460 | 464 |
| 3 | 8,221 | about 4,920 | 506 |
| 4 | 8,570 | about 4,750 | 548 |

2, 3 and 4 players each finished a match; no entity was omitted from a snapshot, and no correction
was snapped (the largest correction with four players was 0.40 units, blended).

### PCSX2 (emulator), `network.mjs`: match, loss, four, restart, settings, adapter all passed

Console against scripted desktop clients. Each match ended with the console in the server's final
state. The figures are from the `network` step of the full suite, on the finished code, one run
each (`runtime/ps2/build/network-xyN9BJ`, with `results.json` and pictures).

| | two players | 10% loss, 40 to 60 ms added | four players, 5% loss, 30 to 40 ms |
|---|---|---|---|
| Late frames | 0 of 2,251 | 0 of 2,019 | 0 of 2,339 |
| Frame work avg / max (us) | 1,496 / 3,734 | 1,436 / 5,069 | 1,535 / 4,779 |
| Prediction call avg / max (us) | 194 / 1,725 | 229 / 3,543 | 199 / 2,534 |
| Interpolation call avg / max (us) | 45 / 138 | 43 / 142 | 58 / 184 |
| Corrections of snapshots (units) | 0 of 396 | 12 of 333, at most 0.774 | 5 of 419, at most 0.161 |
| Snapped / overflow / resyncs | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 |
| Console bytes/s down / up | 6,067 / 4,563 | 5,369 / 4,039 | 7,231 / 4,357 |

EE heap high-water 14,300 bytes, main stack at most 12,960, IOP free 1,191,936. Sizes are in
`docs/MEMORY_BUDGETS.md`. Pictures looked at: play, loss, four players, the result screens. In an
earlier run of the same test the loss match's largest correction was 0.133 units; the 0.774 here
was below the 1.0 at which a correction stops being blended.

### Checks

- MSVC Release build of `build/`: no warnings. CTest Release 42/42.
- ASan (`-DP2E_ASAN=ON`, a `build-asan/` tree since removed): CTest 42/42, no AddressSanitizer
  report. The only warnings in that build are C5072 (ASan without debug information).
- `powershell -File tests/emulator/suite.ps1 -OutDir runtime/ps2/build/suite-m049`: exit 0, all 52
  steps PASS: build-vu, build-ee, build-off, build-lean, vu_layout, the 14 scene steps, compare,
  compare-menu, indexed, atlas, sectors, effects, vehicles, walkthrough, boot, memory, profile,
  diag, dma, saves, gameplay, combat, enemy, arena, network, dialogue, rpg, racing, streaming,
  mixer, disc, mmce, saves-mmce, crash, recovery, soak-short, skinning, animation, features.
- The arena step's single-player result line equals `tests/unit/arena/expected.txt`
  (`score=5:0:1:1 ... input=bbcb9a4b`), and the replay tests are unchanged.
- The private PCSX2 instance is stopped with Ethernet off.

## Limits and what is not done

- Only rifle shots are lag compensated. Drones' shots and pulse bolts are judged in the present.
- Prediction covers movement and looking. Muzzle flash, hit marker, damage, pickups and score
  wait for the server.
- A predicted player collides with moving colliders where they are drawn (133 ms behind the
  newest snapshot), so a moving door or platform would cause corrections. The arena has none.
- One console at a time was tested; the other players were desktop clients.
- Not tried: a real console, a real network or the Internet, a person playing.

## Contract text proposed

`docs/INTERFACE_CONTRACTS.md` was not edited.

**C3/C5**, replace "Implemented for two 2D actors ..." with:

> `runtime/common/include/p2e/actors.h` holds up to four actors (`P2E_ACTOR_SLOTS`).
> `p2e_actors_bind` binds two, 2D or first person; `p2e_actors_add` binds a third and fourth,
> first person only, before the first step. The 2D game and its messages stay at two
> (`P2E_NETGAME_PLAYERS`). `p2e_actor_move` is one actor's movement and collision for one step,
> without sounds, triggers or scripts.

**C14**, replace "No client prediction and no lag compensation ..." with:

> A client predicts its own actor's movement and looking with `p2e_actor_move`, from the commands
> the server has not applied, and reconciles with each snapshot (`p2e/predict.h`, 64 commands).
> Other actors and replicated entities are drawn 8 ticks behind the newest snapshot
> (`p2e/interpolate.h`). A person's rifle ray (`p2e_actor_hitscan`) is judged against the boxes as
> the shooter saw them (`p2e/lagcomp.h`): the server holds the claimed `view_lag` to what the
> datagram's ACK allows and rewinds at most 30 ticks. Geometry and boxes that cannot be shot block
> both as they were and as they are (`p2e_hitscan_posed`). Every rule stays the server's.

Under **Server**: "up to four humans in slots 0 to 3; bots fill the other sides". Under **Wire**:

> Wire 2.0, the version byte of every message; a 1.0 HELLO is answered with a 1.0 REJECT, reason 1.
> WORLD_SNAPSHOT carries 1 to 4 actor entries and variables 0 to 47, and INPUT byte 5 is
> `view_lag`; the layout is in `docs/NETWORK_PROTOCOL.md`. The projectile mailbox is variables 48
> to 63.

**C23**: add `predict,interpolate,lagcomp` to the staged `net/src` list; add `actor3`, `actor4` to
the settings keys; "two first-person players" becomes "two to four"; "Wire 1.0 is unchanged"
becomes "Wire 2.0".

## How to check

`cmake --build build --config Release`, `ctest --test-dir build -C Release`,
`build\Release\p2e_netarena_tests.exe` for the host figures, and
`node tests/emulator/network.mjs build\Release\p2cook.exe build\Release\netplay_arena_server.exe
build\editor\Release\netplay_arena_desktop.exe` with the private instance set up and stopped.
