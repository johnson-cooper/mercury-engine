# Testing

| Level | Command | Covers |
|---|---|---|
| Unit | `ctest --test-dir build -C Debug` | Cook/load round trip, determinism, OBJ and glTF/GLB import, font cooking and text layout, the two-player server over loopback, math, ADPCM, corrupt and fuzzed PAKs, playing both platformer levels, a scripted walk through the first-person demo (collision, stairs, switch, door, hazard, goal, culling), document hierarchy, undo, autosave, scenes, GS texture limit |
| One area | `ctest --test-dir build -C Debug -R core.<area>` or `p2e_tests <area>` | The areas are listed in `CMakeLists.txt`; they include replay determinism, component round trips and collision fixtures |
| Golden fixtures | `ctest -R "golden\|headless"` | A frozen format-2 project and format-5 PAK still load; the runtime plays the PAK without the cooker ([fixtures](../tests/fixtures/README.md)) |
| Memory safety | configure with `-DP2E_ASAN=ON`, run `p2e_tests` | Out-of-bounds in validation and loading |
| Editor visual | `mercury-engine <proj> --screenshot out.png [--select <entity name>] [--game] [--play] [--tool paint --drag x0,y0,x1,y1] [--save]` | Manual inspection of views and painting; no pixel comparison yet |
| Export | `mercury-engine <proj> --build` | Stage, PS2Build, launch |
| Emulator | `tests/emulator/*.mjs` with the private instance | Proxy isolation, scene heartbeat, VU/EE/clipping/bad-PAK cases (`cases.mjs`), 2D transforms, dense batches and replayed level changes (`platformer.mjs`); see `docs/HARDWARE_VALIDATION.md` |
| Picture | `node tests/emulator/compare.mjs <p2cook> <editor> <demo> <game.elf> <EE-only game.elf>` | Desktop preview against PCSX2 from 14 viewpoints; VU1 against the EE path. The last one holds cooked text and also checks that the letters are in the same places. With `--menu` instead of a project it compares the highlighted title screen of the scripted sample |
| 3D playthrough | `node tests/emulator/walkthrough.mjs <p2cook>` | Finishes the first-person demo in PCSX2 by injected input |
| Scripted sample | `node tests/emulator/gameplay.mjs <p2cook>` | Plays Lantern Keeper on the PS2 build: scripts, pool, keyframes, fades, save and resume. The player is put on each goal, not walked there |
| Combat | `node tests/emulator/combat.mjs <p2cook>` | A scripted first-person scene shot by injected input: same outcome as the host test, hitscan cost in PCSX2 cycles |
| Navigation | `node tests/emulator/enemy.mjs <p2cook>` | A scripted enemy that patrols, chases and loses the player by injected input: same outcome as the host test, path search cost in PCSX2 cycles |
| Arena match | `node tests/emulator/arena.mjs <p2cook>` | A full match against the bots from scripted pad input: same result line as the host test `core.arena`, frame cost and late frames in PCSX2 |
| Racing sample | `node tests/emulator/racing.mjs <p2cook>` | A three-lap race from the start menu by the pad replay of the host test `core.racing`: same finishing order and laps, times within 2%, no late frame apart from card access, frame cost, and after a restart the best lap read back from the card. Pictures of the countdown, the race, the results and the menu |
| Dialogue and quests | `node tests/emulator/dialogue.mjs <p2cook>` | Talk, accept a quest, receive an item, finish, save to a card, restart and load by injected input: same result line as the host test |
| Role-playing sample | `node tests/emulator/rpg.mjs <p2cook>` | The whole game under each set of combat rules, with a defeat and a memory card save and load: same two lines as the host test `core.rpg`. CTest `netarena` covers the networked arena and `netparty` the co-op game on the host alone |
| Network client | `node tests/emulator/network.mjs <p2cook> <netplay_arena_server> <netplay_arena_desktop> <netplay_rpg_server> <netplay_rpg_desktop> [LAN address]` | [See below](#network-client-on-pcsx2) |
| Skeletal animation | `node tests/emulator/skinning.mjs <p2cook> <mercury-engine> <p2e_skin_dump>` | Skinned positions on the console against the host from the same mid-blend state, the picture against the editor's Play view on the VU1 and EE paths, and skinning cost at 1,008, 4,032 and 12,288 vertices. CTest `core.skinning` covers the importer, limits, poses and blending |
| Animation events, sockets, root motion | `node tests/emulator/anim.mjs <p2cook> <p2e_anim_dump>` | One behaviour file runs in the console ELF and on the host, and what both print is compared: events and the steps they arrive in, attached entities' transforms and root motion. Then the added cost per step. CTest `core.animation` checks each rule against the source glTF, the cooker's refusals and damaged PAKs |
| Vehicles and tracks | `node tests/emulator/vehicles.mjs <p2cook> <mercury-engine> <p2e_race_dump>` | Eight computer cars race two laps after a scripted countdown: finishing order and lap counts against the host's, lap times compared, the picture against the editor's, no late frame, the cost of the vehicles and unchanged memory figures. CTest `core.vehicles` checks each driving, gate, lap, camera and computer-driver rule and the cooker and loader checks |
| Native gameplay and saves | `node tests/emulator/saves.mjs <p2cook>` | Cold boots with disposable private cards, script timer, scene and variables, two save copies, recovery, browser files and storage errors |
| DMA fault injection | `node tests/emulator/dma_fault.mjs <p2cook>` | Fail a GIF flush before meshes and a VIF1 wait at the second segment boundary. The test drains real DMA first, then checks that the last sent buffer remains unchanged and no further submits occur. |
| VU1 layout | `node tests/emulator/vu_layout.mjs` | Addresses shared by C and VCL |
| Diagnostic | `node tests/emulator/diag.mjs <cooked platformer directory>` | Unattended UNKNOWN / SKIP results, file and stdout equality, timing, damaged data, injected pad answers and read-only card consent on a disposable card |
| PS2 telemetry | `node tests/emulator/profile.mjs <cooked platformer directory>` | Paired PS2Build builds, 300-frame work cost, two held button combinations, file contents, independent IOP samples, injected tick debt after timing, inclusive gaps and perf exclusions |
| Audio mixing | `node tests/emulator/mixer.mjs <p2cook>` | A scripted sequence of one-shots, loops, pitch and position changes and music fades: the voices, volume and pitch registers, envelopes and faded music levels read back from the SPU2 match `tests/fixtures/mixer/expected.txt`, which CTest `core.audio` checks on the host along with each queue, allocation, handle, level, position and fade rule. A loop is still sounding after several of its lengths. Prints the EE cost of the audio step. It does not show how anything sounds: [samples/listening](../samples/listening/README.md) is for a person |
| Streaming | `node tests/emulator/streaming.mjs <p2cook>` | Two scenes swapped back and forth from `host:`, USB and memory card: group loads and releases, per-scene textures, looping streamed music without underruns, saves meanwhile, damaged files |
| EE crash | `node tests/emulator/crash.mjs <p2cook>` | Test-only BREAK, serial fields, seven screen rows, [EPC to source](CRASH_DIAGNOSTICS.md) |
| Stability | `node tests/emulator/soak.mjs <p2cook> [cycles] [idle seconds]` | 60 cycles by default, each with five group changes and a restart, then 300 seconds of idle streaming |
| Recovery | `node tests/emulator/recovery.mjs <p2cook>` | Short card write, unavailable audio service, transient and repeated scene-group read errors, invalid PAK magic |
| Indexed textures | `node tests/emulator/indexed.mjs <p2cook> <game.elf> <EE-only game.elf>` | T4 and T8 imported images, CLUT page accounting, exact viewport RGB comparison with CT32 on both paths |
| Models with several textures | `node tests/emulator/atlas.mjs <p2cook> <mercury-engine> [game.elf]` | A generated model of four textures and one untextured part, in full colour and indexed8: PCSX2 against the editor's Game view, per panel. Builds the runtime if no ELF is given. CTest `core.atlas` checks where every material's colour lands, each case that cannot use an atlas, and import |
| World sectors | `node tests/emulator/sectors.mjs <p2cook> <mercury-engine> [game.elf]` | A generated level of three sectors and two slots in PCSX2 with streamed music: a camera path that loads five times and releases three, no late frame while loading, unchanged memory figures, pictures against the editor's Game view at both ends, and a damaged sector that the game survives. CTest `core.sectors` checks grouping, budgets, the cooker's rules, every new loader check, the policy, unloaded behaviour and saving |
| Benchmarks | `node tools/benchmarks/run.mjs <p2cook>` | Eleven still scenes, one per cost; results in `docs/BENCHMARKS.md` |
| Performance regression | `node tools/benchmarks/check.mjs <run.json>` | Compare the runner's `--out` file with [the PCSX2 baseline](BENCHMARKS.md#check-a-build) |
| Benchmark checker | `node --test tools/benchmarks/check.test.mjs` | Pass, regression and invalid-input exit codes without launching PCSX2 |
| Budget check | `p2cook budget <project.p2proj>` | Fails when a project cannot fit the console |
| Hardware | `docs/HARDWARE_VALIDATION.md` | Pending; needs a console |

## PS2 feature checks

Run `node tests/emulator/features.mjs <p2cook>` from the root with the private
instance set up and stopped. This is also the last step of the combined suite.
It builds the untouched template, explicit full features, each single omission
(disabling audio also disables streamed music), 2D alone and 3D alone. Each
uses a fresh staging directory and rejects compiler or linker warnings.

For every row the test cooks a matching format 3 starter, adds short resident
music when audio is enabled, checks generated IRX names against the linked
symbols, and checks the EE and unstripped IOP symbols for optional buffers and
workers. It locates GCC binutils through PS2Build's compilation database.
On the private PCSX2 instance it checks rendering, pad input, audio service
telemetry when applicable, and an independent IOP sample through frame 120.
The last boot uses the Crystal Run scripts with a disposable card inserted
and saving disabled. Both load and save must return status 4 (no device).
The separate `boot.mjs` cases include reading a platformer from a card with
saving disabled.

The printed directory under `runtime/ps2/build/features-*` holds `sizes.json`
and the stages with their YAML, compiler output, ELF, PAK and emulator logs.
The [staging recipe](BUILD_SYSTEM.md#feature-selection-for-staged-exports)
describes the flags. Measurements are [in the memory budgets](MEMORY_BUDGETS.md#ps2-feature-builds-m-005).

## Network client on PCSX2

Run `tests/emulator/network.mjs` from the root with the private instance set up and stopped, with
`EthApi = Sockets` in its settings. It needs this computer to have a private LAN address, which
it finds (virtual adapters are passed over) or takes from the last argument or
`P2E_LAN_ADDRESS`. It never changes the computer's network or firewall settings: the console
talks to a relay in Node on the LAN address, and the relay talks to the server on 127.0.0.1. If
the system blocks Node from listening, the check cannot run.

It builds two games with the Network feature, each with a test driver that plays by itself.

The role-playing game boots twice. First the console sits first and plays to the ending in real
time with a desktop player. Then it sits second, turns are taken, a tenth of the datagrams are
dropped each way and 40 to 60 ms of delay added, and the desktop player is stopped in the vault
and another takes the seat. Each time the console's and the desktop client's final variables,
items, quest, equipment, dialogue and entity hash must equal the server's, and no frame may be
late apart from one that changes the scene.

The arena, whose driver plays with the scripted hunter, then boots seven times: a match against the desktop client to its result, where the
console's final positions, variables and entity hash must equal the server's and no frame may be
late while connected; the same with a fixed address, a tenth of the datagrams dropped each way
and 40 to 60 ms of delay; a match of four with three desktop clients, over a lossy, delaying
link; a server stopped mid-match and replaced; the server's lifecycle (below); no settings file,
an unfinished one, no server and a server with other game data; and Ethernet switched off. It sets PCSX2's `EthEnable` and
`InterceptDHCP` for each boot and restores the settings file. Leave `EthEnable` off in the
private instance otherwise: with it on, the disc run of the `sectors` check showed one late
frame, with or without this feature (M-048). Pictures, logs and `results.json`
(frame cost, prediction and interpolation cost, correction sizes, bytes per second, EE memory and
IOP free, emulator figures) stay in
`runtime/ps2/build/network-*`. The pictures and logs show the LAN address: do not publish them.
`P2E_NETWORK_ONLY=coop`, `arena` or `race` runs one game's boots alone, and `lobby` only the lifecycle's.

The arena checks above keep the server's first result on show (`--results 120`) so that the two
final states can be compared. The **lifecycle boot** (`lobby`, M-055) starts the server with a
rotation of two maps, a ready check, a 3 second countdown, a 25 second time limit and a 6 second
results screen, for three seats: the console (which presses Start itself when the ready check
asks), a scripted desktop client and a bot. It waits for three matches in a row and requires, from
the console's log and the server's own event log: the matches begin on map 1, 2 and 1, the console
entered both scenes, no late frame outside the frames that load a scene (they are counted apart,
about 50 ms each), the EE heap equal and the stack within 1 KiB over the matches after the first
load, and no address in the server's log. Pictures of the ready check, countdown, play and results
are kept.

The **race boot** (`P2E_NETWORK_ONLY=race`, M-056) builds the Racing template with the startup
scene `scenes/online.p2scene` (the build then defines `P2E_NET_RACE`: the race client and no arena
code), its test driver `tests/emulator/network_race.c` (a pilot drives the console's car through
the same predicted-state computer driver the game uses; the build wraps the vehicle calls to time
them) and a server of `netplay_racing_server --players 3 --ai 1 --countdown 3 --results 12 --grace 60`
with a desktop client (`--pattern drive`) and a bot. The link is the relay at 10% loss each way,
40 ms delay and 20 ms jitter. Two races of three laps must finish. It compares, for all four cars,
the console's place, finished flag, finish step and laps with the server's `result` lines and
requires the console's car to have finished three laps, no late frame outside a scene load, the EE
heap equal and the stack within 1 KiB between the races, the worst predicted-car replay in one
frame under 8000 us, more than 100 datagrams dropped (so the link was bad) and no address in the
log. `results.json` has `feel` (replay and pilot cost), `predicted` (commands, replays,
reconciles, corrections) and the memory lines.

`features.mjs` checks that a build without the feature links nothing of lwIP, the network modules
or either client, and builds the feature with and without 3D.

CTest `netmatch` and `srvconfig` test the lifecycle machine (every state, join, leave and ready in
each, the limits) and the server configuration parser (every key, bad input, the line named in the
error, size caps). `srvconfig` was written first and failed to build until the parser existed.
CTest `netlobby` runs the arena server and scripted clients over the impaired in-process link (10%
loss, 5% duplicates, delay) through the ready check, a countdown stopped by a leave and a join,
players leaving and rejoining in every state, a late joiner, a score limit, a time limit,
an abandoned match and a rotation of two maps with the scores back at zero.

CTest `netrace` (M-056) runs the racing server and scripted clients over the impaired in-process
link (10% loss, 5% duplicates, 3 to 6 ticks of delay and jitter): a race of two people (their
cars driven by the client's pilot) and two computer drivers, held on the grid through the ready
check and countdown, to three laps and the results (places by finishing time, finishers first,
every client agreeing with the server's places, the client's predicted car never far from the
server's and its replay never over 24 commands), and the same track again with a fresh world;
and players who leave and rejoin: in the waiting state, in the ready check (it waits for the
returning player), in the countdown (a leave stops it), in the race (the car is held, coasts to a
stop and is removed when the seat is freed; a newcomer takes the seat and watches, with no car
that race), in the results (the next race gives the seat a car again), and everyone gone in the
race (abandoned, the world entered afresh). The golden bytes of RACE_SNAPSHOT are in
`p2e_net_tests`. The codec and profile tests were written after the code, not before; the golden
bytes were computed by hand from the layout in `NETWORK_PROTOCOL.md`, not by the codec.

CTest `netparty` runs the co-op server and two scripted clients over an in-process link with loss,
duplication, delay and reordering, three games to the ending: in real time and by turns with
players dropping and returning in a dialogue, in the village, in a fight and in the vault, and one
where a player is downed and helped up and then both fall. It compares each client's state with
the server's at checkpoints and prints bytes per second.

## Long and hostile network runs

These are not part of CTest or the suite. They need a Release build (no editor needed) and Node,
use only this computer, and are repeated with their settings from `--seed`.

```powershell
node tools/netplay/soak.mjs --build build --out build/soak30            # 30 minutes
node tools/netplay/hostile.mjs --build build --out build/hostile         # about 4 minutes for each game
node tools/netplay/soak.mjs --build build --minutes 5 --game racing --out build/soak-race
```

`soak.mjs` runs the arena (four players), the role-playing game (two) and, since M-056, the racing game (three bots and one computer driver, `--time-limit 120 --grace 15 --results 8`) at once (`--game` picks): the dedicated
server, scripted clients with no window (`netplay_arena_bot`, `netplay_rpg_bot`: the console's
client states over a real socket, pressing Start when it is offered) and a relay between them
(`tools/netplay/relay.mjs`). Thirteen stretches change the network and stop things:

| Impairment, each way | Delay + jitter ms | Loss | Duplicated | Held 150 ms more |
|---|---|---:|---:|---:|
| clean | 0 | 0 | 0 | 0 |
| mild | 40 + 0..30 | 5% | 2% | 0 |
| harsh | 100 + 0..60 | 10% | 5% | 5% |
| lossy | 20 + 0..10 | 25% | 0 | 0 |

The others are mild or harsh with total silence for 4, 8 and 20 s, or for one client's link for
20 s; clients stopped without a word and started again; and the server stopped and started
again, once while the network is harsh. Jitter and holding reorder datagrams. A client writes
what it holds after every 300th tick's snapshot and the run compares it with the server's own
state of that tick. The arena's server runs its lifecycle in the soak: a rotation of its two maps,
60 second matches and a seat held for 6 s (`--rejoin 6`), and the clients follow it. In a short run
(under 30 minutes) an outage is at most 40% of a stretch so that the clients have time to be
back. A stretch passes when nothing differed and every running client ends it
playing, having agreed within its last 40 s. `report.json` has each client's states and bytes a
second, the server's tick time percentiles and its process memory.

`hostile.mjs` sends junk, oversized, truncated, damaged and replayed datagrams, wrong and old
sessions, far-future sequences and ticks and HELLOs from many ports at its own servers while
scripted players play; an honest client takes a free seat during it; a hostile player joins
properly and lies; the server is restarted; and a forger uses a player's own port and session
(which the protocol does not defend against: that player must be able to come back). To run it
against servers built with the address sanitizer:

```powershell
cmake -S . -B build-asan -DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF
cmake --build build-asan --config Release --target netplay_arena_server netplay_rpg_server
node tools/netplay/hostile.mjs --build build --servers build-asan --out build/hostile-asan
```

The sanitizer's runtime library must be on `PATH` (a Visual Studio developer prompt has it).

The console's long run is `network.mjs` with `P2E_NETWORK_SOAK` set to the minutes for each
game, or for the one `P2E_NETWORK_ONLY` names. The console's build plays by the same plan
against desktop bots; `soak-<game>.json` in the output folder has its states, state checks, late
frames, frame work percentiles and EE and IOP memory over the run. Its `server_gone` lists
each time the console said the server had stopped answering, with the datagrams the relay had
passed to it in the 3 s before: none for a silence the plan made.

For the arena, `prediction` lists peak total prediction, peak reconciliation, maximum movement-step
time and replay steps in each reporting window. A window can span an impairment change. The
`corrections` samples are cumulative within each session attempt and include transitions into and
out of budget fallback. The soak fails on any console arena frame that starts more replay steps
than its policy allows or spends more than 6 ms reconciling.

Arena `receive_gaps` records a gap of at least one EE second when the socket resumes receiving.
It includes successful datagrams and polls that returned would-block. On Windows with Npcap
installed, `python tests/emulator/network_capture.py <arena-stage>/build/bin/NETWORK.CFG <seconds>`
counts the relay's UDP datagrams at the host loopback boundary in UTC second buckets by
destination port. Match those ports with the private emulator's `DEV9: Socket: Binding UDP fixed
port` lines. This measures arrival at the adapter's host endpoint. The emulated socket and the
host trace supply distinct counts. The capture writes counts and timestamps, with no payloads
or addresses. [Npcap loopback interface](https://npcap.com/guide/npcap-devguide.html#npcap-feature-loopback)

## World sectors: the music's timing

On a disc, whether a sector load can disturb a frame depends on where the music's reads fall
against the loads, so one passing run shows one phase. Two settings of `sectors.mjs` move and
show it. Both build their own ELF, so no `game.elf` may be given.

- `P2E_MUSIC_DELAY_MS=<0 to 1000>` holds the first frame back after the music starts. A change
  to how the console reads or prints is checked with 0, 50, 100 and 200.
- `P2E_STALL_TRACE=1` times on the EE every stdout write, file read, SIF call and drawing step,
  and prints the frames around a late one as `P2E trace` lines in `disc.log`. The calls
  themselves move the phase a little, so a delay that was late without it may not be with it.

The code of both is `tests/emulator/sectors_timing.c`, put in place with the linker's `--wrap`.
A game carries none of it. To see the IOP's side too, `tests/emulator/sectors_iop_trace.patch`
(temporary, never committed to `runtime/`) times the music reader's own file calls.

## Particles, sky and decals

`node tests/emulator/effects.mjs <p2cook> <mercury-engine>`, with the private instance set up and
stopped, writes its own scene: a sky, an alpha, an additive and a canvas emitter at 512
particles together, and a mark that a script places on a wall with a hitscan. The emitters move
along paths and leave unchanging particles behind, so that the picture stops changing. The check
requires the console's picture to match the editor's, that the same comparison would notice a
missing sky, particles or mark, that the memory figures do not move, and that the particles cost
under 2 ms of EE time a frame, with three loads: the scene above, 512 large ones over the sides
of the view and 512 on the canvas. The host tests are `core.particles`, `core.sky`,
`core.decals` and `document`.

## Combined Windows emulator suite

From the repository root, set up the private instance once, stop it and run

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests/emulator/suite.ps1 -OutDir runtime/ps2/build/suite-local -Cook build/Release/p2cook.exe -Editor build/editor/Release/mercury-engine.exe
```

Every parameter is optional (`-SkinDump`, `-AnimDump` and `-RaceDump` name the host dump tools).
The defaults are a fresh suite directory
and the Release binaries shown. Existing output paths are refused. Each step
logs under `<OutDir>/logs`. A failure returns a nonzero exit code. With
`-Cleanup` a successful run removes only its newly created suite directory.
Fixtures that create separate working directories keep their own logs and
images under runtime/ps2/build. The suite uses build/tmp for TEMP and TMP.
It includes the VU1, EE-only, profile-off and lean builds, the emulator
checks above with a short soak, and the two diagnostic boots. Run the full
benchmark comparison separately.

With MSVC, ASan executables need the compiler's `bin/Hostx64/x64` directory on `PATH`.

The diagnostic tests need the [private instance](EMULATOR_INSTANCES.md) set up and stopped,
the Windows PS2Build GCC tools and a native build of `p2cook`. Run them one at a time from
the repository root. Each prints the path to its staged build and log under
`runtime/ps2/build/`, uses a fresh temporary folder card and restores the private INI.

The soak uses small groups on `host:` so every scene load remains in the measured
frame. The usual profiler excludes synchronous save frames. One save every four
cycles overwrites the alternating files. The test checks each scene's arena,
the heap break and sampled high-water mark, IOP free bytes, active EE semaphores,
open IOP stream files, playback progress, underruns, read errors, dropped updates
and late frames. It also checks resource use while the same track loops unattended.
The semaphore counts come from test-only wrappers around successful CreateSema and
DeleteSema calls. The IOP counts successful stream opens and closes in the last
two words of the existing audio status reply. These observations can detect
growth across cycles. They cannot rule out transient allocations between samples
or leaks inside an allocator's existing blocks.
Recheck a saved run with `node tests/emulator/soak.mjs --log 60 300 <soak.log>`,
substituting the original cycle and idle counts.

Gaps: no CI, no 2D picture comparison, no automated editor UI test.
