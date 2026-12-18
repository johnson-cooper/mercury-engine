# Benchmarks

## Inclusive presentation telemetry

Flip zero establishes the clock. Every subsequent flip enters a 60-gap
`P2E present v=1` window, including saves and SELECT+START attempts. Gaps include
the preceding log output. `save_us` totals requested save service calls (reads and
writes), `load_us` scene entry including textures and audio, and `report_us` report
writes through close. Waits are averages. GIF measures PATH3 DMA waits, VIF
the VIF1 DMA and completion MARK waits, FINISH the GS event, and vsync the field
wait. Upload waits during transitions also count, so load and waits can overlap.
Sub-microsecond averages truncate to zero. These are EE waits, not processor
utilization. Perf v1 still combines VIF and frame FINISH, includes GIF waits in
submission, and omits frames with a storage request or report attempt.

After the perf history, P2EPERF.TXT includes up to 120 complete present windows
and a lifetime present-total through the last completed flip, including any
partial window. Its p99 is the nearest rank's upper bin edge in microseconds
(100 us bins, exact maximum at or above 102300 us, capped by the maximum).
The maximum and window percentiles use individual gaps. The cost of writing the
file first appears in the next window and can be captured with another press.
Both series compile out with P2E_PROFILE=0.

**Measured in PCSX2 only. Physical PS2 results are pending.** PCSX2 does not time
VU1 or the GS, and its EE timing is approximate. Use these figures to compare builds
under the same emulator settings.

`node tools/benchmarks/run.mjs <p2cook>` generates the scenes, runs each in this worktree's
private instance and prints this table (medians of eight one-second windows; "max" is the
worst frame). The scenes are also in the hardware test package, under `P2EBENCH`.

## Check a build

Use the private instance with software GS, NTSC and standard EE timing. Stop the
instance first. Build the native cooker from the same checkout and run from the
repository root.

```powershell
node tools/benchmarks/run.mjs build/Release/p2cook.exe --windows 8 --out build/current.json
node tools/benchmarks/check.mjs build/current.json
```

The runner discards the first one-second window in each scene. The check compares
the next eight with [the committed PCSX2 baseline](../tools/benchmarks/baseline.json).
It compares the median of window means and the median of window p95 work times.
Either may rise by at most 5% or 15 microseconds, whichever is greater. The
absolute allowance gives short scenes room for timer quantisation and logging.
This is an engineering threshold for emulator comparisons.

There is no allowance for increases in summed late frames or median window
counters for triangles, clipping, culling, batches, binds, sprites, GIF and
chain quadwords, uploads, texture bytes and CLUT bytes. Check changed geometry
and pictures separately before accepting a smaller workload. A changed scene
set or window count, a duplicate scene or a missing metric invalidates the
comparison. Exit codes are 0 for pass, 1 for regression and 2 for invalid input.
Only replace the baseline after reviewing and explaining differences. Generate
candidate data in a separate file first.

## Mercury Engine baseline, 2026-12-14

PCSX2 only, private slot 2, software GS, retail memory, NTSC. The default
VU1 build of `d15d791` used PS2Build GCC v2026.11.11. All 11 scenes held
59.9 FPS and logged zero late frames. Each row summarises 480 measured
frames. The occasional frame that prints the log can pull the mean above
the 95th percentile.

| Scene | Mean work µs | p95 work µs | Max work µs | Triangles | GIF QW | Chain QW |
|---|---:|---:|---:|---:|---:|---:|
| 01_baseline | 109 | 86 | 1329 | 2 | 86 | 51 |
| 02_triangles_8k | 685 | 663 | 1918 | 3440 | 31030 | 2116 |
| 03_triangles_23k | 1853 | 1831 | 3107 | 10815 | 97407 | 6276 |
| 04_clipping | 461 | 439 | 1689 | 1400 | 12686 | 510 |
| 05_fill | 109 | 90 | 1342 | 0 | 98 | 0 |
| 06_sprites | 3401 | 3381 | 4642 | 0 | 3078 | 0 |
| 07_textures_ct32 | 886 | 866 | 2125 | 0 | 1348 | 0 |
| 08_textures_indexed | 888 | 869 | 2253 | 0 | 1354 | 0 |
| 09_entities | 5758 | 5744 | 6998 | 1828 | 16540 | 3560 |
| 10_field | 3780 | 3758 | 5076 | 22994 | 207014 | 12986 |
| 11_field_lod | 1702 | 1680 | 2996 | 6332 | 57070 | 4490 |

## 2026-12-14, Milestone 8 against Milestone 7, NTSC, retail memory, software GS

| Scene | Work before, ms | Work after, ms | Update ms | Submit ms | GS wait ms | Triangles drawn | Texture KiB |
|---|---|---|---|---|---|---|---|
| 01_baseline | 0.12 | 0.11 | 0.02 | 0.06 | 0.00 | 2 | 32 |
| 02_triangles_8k | 1.69 | 0.69 | 0.03 | 0.15 | 0.48 | 3440 | 32 |
| 03_triangles_23k | 3.99 | 1.85 | 0.05 | 0.35 | 1.44 | 10815 | 32 |
| 04_clipping | 0.51 | 0.46 | 0.03 | 0.32 | 0.09 | 1400 | 32 |
| 05_fill | 0.11 | 0.11 | 0.03 | 0.06 | 0.00 | 0 | 32 |
| 06_sprites | 3.52 | 3.40 | 0.82 | 2.56 | 0.00 | 0 | 32 |
| 07_textures_ct32 | 0.91 | 0.89 | 0.16 | 0.70 | 0.00 | 0 | 528 |
| 08_textures_indexed | 0.91 | 0.89 | 0.16 | 0.71 | 0.00 | 0 | 280 |
| 09_entities | 10.71 | 5.76 | 3.63 | 1.94 | 0.17 | 1828 | 32 |
| 10_field | (new) | 3.78 | 0.07 | 0.71 | 2.98 | 22994 | 32 |
| 11_field_lod | (new) | 1.70 | 0.07 | 0.76 | 0.85 | 6332 | 32 |

All scenes held 59.9 FPS with no late frames, before and after. Update, submit, GS wait,
triangles and texture columns are the "after" run.

Where the changes came from, as measured on the way:

| Change | Measured effect (PCSX2, work per frame) |
|---|---|
| Cluster culling and cached transforms (shared) | 09: submission 7.4 to 5.4 ms, update 3.2 to 4.7 ms |
| Keeping the sphere of a centred object that only turns | 09: update 4.7 to 3.6 ms |
| Prebuilt VIF1 lists and cheaper per-mesh setup (PS2) | 03: submission 3.3 to 0.35 ms; 09: submission 5.4 to 1.9 ms |
| Levels of detail | 10 against 11: 3.8 to 1.7 ms, 22,994 to 6,332 triangles |

What the table says, in PCSX2:

- Moving entities now cost more to update (3.6 ms for 1,500) than to draw.
- With cheap submission the EE reaches the end of the frame sooner and waits for the GS, so
  "GS wait" rose in 03. Whether a console waits for VU1 or for fill is unknown until measured.
- The LOD scene's picture differs from the full one at a distance by design. The other changes
  keep pictures identical: the 13-view VU1 captures of the submission work match bit for bit.

## Streaming (PCSX2, `tests/emulator/streaming.mjs`)

Two scenes swapped back and forth with streamed music and saves: the longest scene group load
was 33 ms from `host:`, 305 ms from the memory card and 1,063 ms from the emulated USB stick;
no stream underruns. PCSX2 does not reproduce a real stick's or card's seek and read times.

## Audio mixing (PCSX2, `tests/emulator/mixer.mjs`)

2026-12-16, NTSC, retail memory, 2,669 mixer updates of the check's sequence: one-shots, up to 8
loops with pitch and position changes, music fades and streamed music. EE cycles at 294.912 MHz
and EE timer microseconds. **Emulator figures**: PCSX2 does not model the EE's caches or the SIF
faithfully, and none of this was measured on a console.

| Cost | Average | Worst |
|---|---:|---:|
| Mixer update, all of them | 953 cycles (3 us) | 8,011 cycles (27 us) |
| Mixer update that starts voices or changes volumes (199 of them) | 1,016 cycles | |
| The whole audio step of a frame: mixing, levels, the call to the IOP | 6 us | 36 us |

The audio step excludes the check's own printing. A 60 Hz frame is 16,683 us. The M-038 sequence
had no loops (about 730 frames: 104 cycles average, audio step 2 us average and 24 us worst), so
the two are not a before and after.

## Skeletal animation (PCSX2, `tests/emulator/skinning.mjs`)

2026-12-16, NTSC, retail memory, software GS, VU1 path, `-O2`. The character has 32 joints and
two weights a vertex, is lit, in view and blending between two clips in every measured frame.
**Palette** and **vertices** are EE cycle counts of the two skinning calls at 294.912 MHz; the
frame columns come from the profiler's 60-frame window. These are emulator figures. PCSX2 does
not model the EE's caches or stalls faithfully, so a console may differ considerably; none of
this was measured on one.

| Characters x vertices | Palette, us each | Vertices, us each | Cycles a vertex | Skinning, us a frame | Work, us a frame | p99 | Late of 60 |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1 x 1,008 | 206 | 1,251 | 366 | 1,457 | 1,598 | 3,274 | 0 |
| 1 x 4,032 | 206 | 3,904 | 286 | 4,110 | 4,354 | 5,852 | 0 |
| 1 x 12,288 | 206 | 11,846 | 284 | 12,052 | 12,575 | 14,097 | 0 |
| 12 x 1,008 | 206 | 1,251 | 366 | 17,488 | 18,129 | 19,807 | 60 |
| 1 x 12,288, not skinned | | | | 0 | 801 | 2,449 | 0 |

- A 60 Hz frame is 16,683 us. Twelve characters of 1,008 vertices miss it on skinning alone
  and run at 30 Hz, so the scene limit of 12,288 vertices is a ceiling, not a 60 Hz budget.
- The same 12,288 vertices cost about 16 times as much skinned as static (12.6 ms of work against
  0.8), since a skinned draw cannot use its prebuilt VIF1 list and the EE computes every vertex.
- Skinned positions from the console and the host, from the same mid-blend state, differ by at
  most 0.000001 m, and normals by 0.0000004. The console picture and the editor's Play view differ
  by 0.38 levels of 255 on average; the VU1 and EE-only paths draw it identically.
- Skinning on VU0 or VU1 has not been tried. This CPU path is the reference for it.

## Events, attached entities and root motion (PCSX2, `tests/emulator/anim.mjs`)

2026-12-16, NTSC, retail memory, software GS, VU1 path, `-O2`. Six characters of 1,008 vertices
and 32 joints play one looping clip. **Plain** has 16 cubes as ordinary children of them; **full**
has 8 events and root motion on every character and the 16 cubes attached to their hands and
heads, so every attached entity is posed and moved in every step. **Step**, **clips** (events and
root motion) and **joints** (the 16 joint poses) are EE cycle averages over 300 steps at
294.912 MHz; the other columns are the profiler's 60-frame window. Emulator figures, not a console's.

| | Step, us | Clips, us | Joints, us | Work, us a frame | p99 | Late of 60 |
|---|---:|---:|---:|---:|---:|---:|
| Plain | 45 | 7 | 0 | 8,793 | 10,300 | 0 |
| Full | 508 | 21 | 318 | 9,257 | 10,784 | 0 |

- One attached entity costs about 20 us a step while its character's pose changes, or 2% of a
  60 Hz frame for all 16. A joint pose walks the chain from the joint to the root; a held clip
  (speed 0) is not posed again.
- The rest of the difference, about 150 us, is the events reaching 6 scripts (240 in the 300
  steps), root motion and placing the moved entities.
- The console sent the same 36 events in the same steps as the host, with attached entities'
  matrices within 0.00011 and root motion within 0.0000003 m of it.

## World sectors (PCSX2, `tests/emulator/sectors.mjs`)

2026-12-16, PCSX2 software GS, retail memory, with music streaming. These are emulator figures: a
console reads from USB, a memory card or a disc and its times will differ, above all where the
drive has to seek. The table is a boot from `host:`.

| What | Figure |
|---|---|
| Sector group (two meshes of 3,872 and 288 triangles or so, a 256x256 and an indexed 128x128 texture) | 848 to 883 KB |
| Load of one sector while frames go on | 51 to 68 ms, over 3 to 4 frames |
| The start view's sector, before the first frame (checks not spread out) | 24 ms |
| Frames late while a sector loaded | 0 |

From a disc image, where the drive seeks between the music and the sector, the same loads take
0.72 to 0.75 s over 43 to 45 frames and the start view 0.59 s, with no late frame and no music
underrun.

From `host:`, most of a load's time is deliberate: the reader sleeps 2 ms after each 1,024 vertices it checks,
so that the checks never take a whole frame. ELF sizes with and without the feature are in
[MEMORY_BUDGETS.md](MEMORY_BUDGETS.md#world-sectors-m-044).

## Particles (PCSX2, `tests/emulator/effects.mjs`)

2026-12-16, PCSX2 software GS, retail memory, NTSC. Emulator figures, not a console's. PCSX2
does not model the time the GS takes to fill, which on a console grows with the size of
transparent particles and how many lie over each other. Averages of the profile reports; the
cost is `update_us` plus `submit_us`, less the same scene without emitters (151 us).

| Load (512 particles) | EE time | Whole frame's EE work |
|---|---|---|
| None | 0 | 200 us |
| 400 in the world (200 alpha, 200 additive) and 112 on the canvas | 1,501 us | 1,740 us |
| 512 large ones in the world, over the sides of the view | 1,659 us | 1,908 us |
| 512 on the canvas | 885 us | 1,085 us |

That is about 3.2 us for a particle in the world and 1.7 us on the canvas, so no count within
the limit of 512 costs 2 ms; the cooker has no warning below the limit. A console may differ.

## Racing template (PCSX2, `tests/emulator/racing.mjs`)

2026-12-17, PCSX2 software GS, retail memory, NTSC. Emulator figures, not a console's. Four cars,
three laps, one replay of pad input. EE time per frame without the wait for the vertical blank:

| Frames | Count | Late | Work average, worst | of which update average, worst |
|---|---:|---:|---:|---:|
| Whole run | 4,873 | 0 | 2,480 us, 6,267 us | 1,483 us, 4,411 us |
| Racing | 4,062 | 0 | 2,509 us, 6,267 us | 1,514 us, 3,640 us |
| Results | 510 | 0 | 2,235 us, 4,788 us | 1,399 us, 2,743 us |

The two frames with memory card access are counted apart and were late: the save of the best lap,
as the results appear, took 480 ms (`save_us`), and the load at start, from a card with no save,
69 ms. The finishing order and laps matched the desktop's and each lap and finish time was within
one step.

## Arcade vehicles (PCSX2, `tests/emulator/vehicles.mjs`)

2026-12-16, PCSX2 software GS, retail memory, NTSC. Emulator figures, not a console's. Eight
computer-driven cars race two laps of a test track of 11 points inside box walls (72 static
collision triangles), followed by a chase camera. Averages of the profile reports from frame 600
to 1800, against the same scene with the cars as plain meshes.

| | `update_us` | Whole frame's EE work |
|---|---|---|
| Without vehicles | 50 us | 239 us |
| 8 vehicles racing | 456 us | 620 us |

So eight cars cost 406 us, about 51 us each, and no frame was late. A level with many more
collision triangles near the cars costs more for each sweep. The finishing order and lap counts
matched the desktop's; lap times differed by at most one step in 743 (0.13%), since the EE's
floating point rounds differently.


## Long network sessions (M-051)

2026-12-17. Windows 11, MSVC 19.44 Release for the servers and the scripted clients; the console
figures are PCSX2's (software GS, retail memory, NTSC), **not a console's**. One computer, so the
network is the impairment relay's, not a real one. Commands: [testing](TESTING.md#long-and-hostile-network-runs).

### Desktop, 30 minutes of each game (`soak.mjs`)

Server tick time is one step and its publishing, from the server's own histogram. Each game's
server was started three times; the table has the range over the three.

| | Arena, four clients | Co-op, two clients |
|---|---:|---:|
| Server ticks measured | 101,029 | 99,591 |
| Tick time p50 (us) | 29 to 34 | 22 to 24 |
| Tick time p95 (us) | 105 to 112 | 83 to 92 |
| Tick time p99 (us) | 185 to 233 | 139 to 164 |
| Worst tick (us) | 9,478 | 3,626 |
| Client receives, clean network (B/s) | 8,726 | 3,677 |
| Client sends, clean network (B/s) | 4,538 | 4,537 |
| Largest datagram (bytes) | 602 | 267 |
| State checkpoints compared / differing | 1,225 / 0 | 602 / 0 |

Bytes are UDP payload as the client sent and was sent them. With the other impairments they
stayed within 2% of these while a client was connected; stretches with a client away, a
server stopped or silence are lower by that time.

Server process memory (private bytes), at the start, in the middle and at the end of each of the
three runs of the server:

| | Run 1 | Run 2 | Run 3 |
|---|---|---|---|
| Arena | 2,596,864 / 2,506,752 / 2,506,752 | 2,592,768 / 2,531,328 / 2,531,328 | 2,617,344 / 2,519,040 / 2,519,040 |
| Co-op | 1,662,976 / 1,572,864 / 1,572,864 | 1,662,976 / 1,605,632 / 1,605,632 | 1,667,072 / 1,581,056 / 1,581,056 |

Working sets were 5.0 to 6.3 MB. Nothing grew.

### Console client, 30 minutes of each game (`network.mjs`, `P2E_NETWORK_SOAK=30`)

One console client with desktop scripted clients: one in co-op, three in the arena. The arena was
run twice; where the second run's worst differs it follows the first. "Frame work"
is the EE's, per connected frame, in 20 us steps; the build carries the test driver.

| Figure | Co-op | Arena, four players |
|---|---:|---:|
| Connected frames | 102,000 | 99,000 |
| Late frames outside a scene load | 0 | 0 |
| Frame work p50 / p95 / p99 (us) | 660 / 860 / 2,240 | 1,480 / 3,040 / 4,400 |
| Frame work average / worst (us) | 701 / 4,470 | 1,710 / 13,675, then 16,083 |
| Update average / worst (us) | 266 / 2,614 | 678 / 12,631, then 15,001 |
| Prediction, one call, average / worst (us) | none | 259 / 11,553, then 14,017 |
| Scene loads / longest (us) | 63 / 16,684 (one frame, over `host:`) | 0 |
| State checkpoints compared / differing | 156 / 0 | 151 and 157 / 0 |
| Console sends / receives over the run (B/s) | 4,352 / 3,542 | 4,234 / 8,417 |
| Server tick p50 / p95 / p99 (us), three runs | 29 to 30 / 91 to 95 / 122 to 128 | 29 to 32 / 104 to 123 / 164 to 221 |
| Server private bytes, start / end of the runs | 1,634,304 to 1,671,168 / 1,576,960 to 1,605,632 | 2,605,056 to 2,613,248 / 2,514,944 to 2,551,808 |

The bytes are over the whole run, silences and stopped servers included. The arena's worst
prediction call, which is most of its worst frame, is far above its average: the client replays
up to 64 commands in one call, and the worst frame left 0.6 ms of an NTSC frame. No frame was
late, but a level with more to collide with, or a real console, could miss one there. Memory is
in [memory budgets](MEMORY_BUDGETS.md#long-network-sessions-m-051).

## Network racing (M-056)

Emulator and desktop figures, not hardware. Commits `d51dac8` to the one that records this section.

| Run | Result |
|---|---|
| Real UDP, `netplay_racing_server --players 2 --ai 2` and two bots, one race of three laps | all four cars finished: computer drivers in 73.0 s and 76.4 s, the people's cars (driven by the client's pilot) in 83.6 s and 88.5 s; a second race began on the same track; server step average about 42 us, tick p99 130 to 240 us; per seat 3,570 bytes/s out, 4,560 bytes/s in (INPUT 76 bytes at 60 Hz); the largest snapshot 238 bytes of the 1,200 allowed |
| `soak.mjs --minutes 5 --out build/soak-race` (arena, co-op and racing at once; racing: three bots and one computer driver, races of 120 s limit, 15 s grace) | all 13 stretches pass in all three games; 0 state mismatches; 0 deaths; racing server tick p50 26 to 28 us, p95 84 to 89 us, p99 166 to 230 us, worst 898 us; working set 6.16 to 6.26 MB over the run (15 samples, three server runs); each bot about 4.4 KB/s up and 3.5 KB/s down on a clean link; 41, 42 and 38 state checks matched |
| `hostile.mjs --game racing`, seed 1 | passes: no program died, tick rate and memory kept, the honest client got in, no state check differed, every player playing at the end |
| PCSX2, `network.mjs` race boot (`P2E_NETWORK_ONLY=race`): console, desktop client and bot with a computer driver in the fourth seat, relay at 10% loss, 40 ms delay, 20 ms jitter, two races | all four places, finished flags, laps and finish steps equal to the server's in both races (console and server agree to the step: race 1 steps 5334, 5043, 5290 and 4602, race 2 5311, 5037, 5291 and 4600); 11,768 connected frames, **0 late**; frame work average 2,482 us, p50 2,460, p95 3,140, p99 4,060, worst 6,631 us (update average 1,498, worst 5,274); 3.2 KB/s down and 4.1 KB/s up under loss |

**Replay cost on the console (acceptance: under 8 ms).** The build wraps `p2e_vehicle_advance`,
`restore` and `pose`, and the time they take in one frame is summed: prediction and reconciling
cost 96 us a frame on average and **506 us at worst** (a frame that replayed up to 13 unanswered
commands, about 39 us a step); drawing the other cars' poses 16 us on average and 55 us at worst.
At the bound of 24 commands a replay would take about 0.9 ms by the same figure (extrapolated,
not measured: the worst replay seen was 13 steps; `predicted.most_replayed` was 12 and 25,070
steps were replayed for 10,565 commands). 2,371 snapshots reconciled; 2 corrections, 2 blended, 0
snapped; the prediction error averaged 0.022 and at most 0.027 world units (as the test reports it);
1 resync. The pilot of the test driver (the computer driver on the predicted car) is test-only
and cost 19 us on average, 65 us at worst. So racing stays far under 8 ms: the whole frame's work
was at most 6.6 ms in this run, of which prediction is under 0.6 ms. These are emulator cycles;
the vehicle step is the same code as the single-player race's.

A second run of the same boot (inside the full `network.mjs`, 11,849 frames) gave the same: 0 late, worst replay frame 510 us (13 steps),
worst frame 6,645 us, heap 14,044 and stack 12,800 to 12,848 bytes at the two results, places equal to the server's.

Not measured: a retail console, a real LAN or the Internet, a player's feel of it.

## Arena lifecycle (M-055)

Emulator and desktop figures, not hardware. Commit `bbec8dd` and later.

| Run | Result |
|---|---|
| PCSX2, `network.mjs` lobby boot: console, desktop client and bot, rotation of two maps, three matches in 72.7 s over the relay | 4200 connected frames, 0 late; frame work avg 1.61 ms, max 5.79 ms; 2 scene loads, 50.05 ms each; 7.4 KB/s down and 4.6 KB/s up; EE heap 12,572 bytes and stack 12,976 bytes at the end of the matches as after the first load; IOP free 1,191,936 bytes |
| Real UDP, server and two bots, 9 matches over two maps (score limit 2) | server tick p99 about 130 us, 8.2 MiB; per client about 6.4 KB/s out, 4.5 KB/s in |
| `soak.mjs --minutes 5`, arena of four bots with the lifecycle (rotation, 60 s matches) and the co-op game | all 13 stretches pass in both; 0 state mismatches; 0 deaths; arena tick p50 21 to 34 us, p99 197 to 219 us; arena server working set 7.26 to 7.33 MB over the run (15 samples); each bot about 8.3 KB/s down and 4.6 KB/s up in the last stretch |

The lifecycle adds two bytes to every WORLD_SNAPSHOT (the largest datagram goes from 1196 to 1198
bytes) and nothing to the other direction.


## PS2 arena replay budget (M-053)

Three 30-minute PCSX2 runs used the same 13-stretch plan and four players. The candidate used
runtime commit `3b80e17`. The first baseline measured all prediction together. The repeat
also timed reconciliation separately and counted replay steps across each frame.

| Figure | Baseline 1 | Baseline 2 | Budgeted |
|---|---:|---:|---:|
| Reported connected frames | 101,400 | 98,400 | 101,400 |
| Peak reconciliation | — | 7.812 ms | 4.227 ms |
| Peak total prediction | 11.574 ms | 7.937 ms | 4.579 ms |
| Most replay steps in a frame | — | 75 | 24 |
| Peak frame work | 13.442 ms | 10.789 ms | 7.625 ms |
| Ordinary corrections / comparable reconciliations | 467 / 8,682 | 347 / 8,377 | 84 / 9,097 |
| Ordinary snaps | 5 | 6 | 1 |
| Largest ordinary positional correction | 1.131 units | 2.967 units | 1.003 units |

In the harsh stretch reconciliation peaked at 4.140 ms, down from 7.812 ms in the
instrumented baseline. The soak checked the 6 ms reconciliation ceiling and 24-step cap on
every candidate frame. The largest single movement step measured 0.687 ms. The deadline is
checked between movement steps, whose costs depend on the scene. The periodic samples
observed 58 budget fallbacks and 44 transitions into or out of fallback within the same life.
The largest such transition moved the displayed position by 1.736 units. Correction counts
use the last periodic sample per attempt. All three runs reported zero late frames and zero
state mismatches. Retail hardware validation remains pending.
