# Physical hardware test checklist

**Nothing in this package has run on a console.** Tick a line only after seeing it
happen on real hardware. Write down failures with a photo of the screen.

## Set up

`P2E` is the 2D platformer, `P2E3D` the first-person demo and `P2EGAME` the scripted sample.
The first two share one `game.elf`; `P2EGAME` has its own, with its scripts linked in. Copy each
whole folder to one of the places below (read the folder's name where the table says `P2E`):

| Device | Where | Start |
|---|---|---|
| USB stick, FAT32 or exFAT, MBR | `P2E/` in the root | `mass:/P2E/game.elf` |
| Memory card in slot 1 or 2 | `P2E/` in the root (copy with the launcher's file browser; keep the upper-case name `GAME.PAK`) | `mc0:/P2E/game.elf` or `mc1:/...` |
| PC through ps2link | both files in the served folder | `host:game.elf` |

The launcher (for example wLaunchELF) is not part of this repository. Booting from
disc, HDD, MX4SIO or MMCE is not supported.

## Record

Date, operator, console model (SCPH number), region, display and cable, launcher
and version, device and path used, build identifier and hashes from `BUILD.txt`.

## Checks

Boot, once per device and per console (Fat and Slim)

- [ ] Cold boot reaches the game. Time from launch to first picture: ____
- [ ] Relaunch from the launcher after a reset works.
- [ ] Two USB sticks or a slow stick: still boots, or shows the error within about 10 s.
- [ ] `GAME.PAK` removed: a readable "Cannot open GAME.PAK" screen with build, device and paths.
- [ ] USB stick pulled right after launch: a readable error, no silent hang.
- [ ] Truncated `GAME.PAK`: a readable error.

Video and timing

- [ ] NTSC: picture centred, stable, no flicker beyond normal interlace.
- [ ] PAL: same, and game speed matches NTSC.

Audio (listen)

- [ ] Music plays and loops without clicks or gaps.
- [ ] Jump, coin, hurt and goal effects are heard, correct pitch, not clipped.
- [ ] Music continues across the level change.

Pad (port 1)

- [ ] D-pad and left stick move; analog mode switches on by itself.
- [ ] Unplug and replug while playing: control returns.
- [ ] Start with no pad, then plug one in.

Play

- [ ] Level 1 to level 2 and back, coins and counter correct, hazards restart.
- [ ] 15 minutes without a freeze or an error screen.

3D demo (`P2E3D`)

- [ ] The room is lit and fogged; no missing, flickering or stretched triangles when walking
      close to walls, looking straight down, or turning quickly.
- [ ] Left stick or D-pad walks, right stick looks, cross jumps, square uses the console.
- [ ] Three cells, the console, the bay door and the lift can be completed.
- [ ] Frame rate in the start room and in the reactor hall (`P2E render` and `P2E heartbeat`
      lines if captured, otherwise whether motion is smooth): ____
- [ ] No tearing or z-fighting on distant surfaces (note where).

## Scripted sample and memory card saves (`P2EGAME`)

Use a memory card you can afford to lose: the save code has never touched a real one.

- [ ] Title screen: square with no save shows NO SAVE FOUND; cross starts the garden.
- [ ] Fireflies rise, wisps patrol and send you back, lanterns light, the gate rises after
      the third, and the exit returns to the title.
- [ ] Touch the well: GAME SAVED appears. Note how long the picture stalls: ____
- [ ] Power off, start again, press square: the lanterns you had lit are still lit.
- [ ] The console's browser shows the save with its title and an icon, not as corrupted.
- [ ] No card, or a full card: COULD NOT SAVE appears and the game carries on.
- [ ] Pull the card during a save, then continue: the previous save still loads.

## Memory and performance

- [ ] With writable media and at least 72 KiB free, hold SELECT+START for
      three seconds. Check that PERF SAVED appears once and clears.
- [ ] Release and press again. Check that the game resumes and the new
      P2EPERF.TXT beside GAME.PAK contains the build ID, ready and memory
      lines, then up to 120 recent performance windows in order.
- [ ] On a read-only device, check for PERF FAILED and continued play.

## Benchmarks (`P2EBENCH`)

Each folder is one still scene that stresses one thing. For each: start its `game.elf`, wait
ten seconds, press SELECT+START, then keep the `P2EPERF.TXT` it wrote. Open the file in the
editor (PS2 Budget, Profiler, Open report) or read the `P2E perf` lines.

- [ ] 01_baseline
- [ ] 02_triangles_8k and 03_triangles_23k: note whether motion or the label flickers.
- [ ] 04_clipping
- [ ] 05_fill
- [ ] 06_sprites
- [ ] 07_textures_ct32 and 08_textures_indexed: both show the same picture.
- [ ] 09_entities

Compare with `docs/BENCHMARKS.md`, whose numbers are from PCSX2.

The game prints `P2E mem`, `P2E heartbeat` and `P2E draw` lines once a second on
the EE console. They are only visible with ps2link or a serial (EE SIO) cable.
If captured, keep the whole log: heap and stack high-water, `scan_us`, `frame_us`
and `dropped` are console measurements that do not exist yet.
