# Physical hardware test checklist

**Nothing in this package has run on a console.** Tick a line only after seeing it
happen on real hardware. Write down failures with a photo of the screen.

## Set up

`P2E` is the 2D platformer, `P2ESTREAM` the same platformer with 40 s of music that streams
from the device, `P2E3D` the first-person demo and `P2EGAME` the scripted sample.
The first three share one `game.elf`; `P2EGAME` has its own, with its scripts linked in. Copy each
whole folder to one of the places below (read the folder's name where the table says `P2E`):

| Device | Where | Start |
|---|---|---|
| USB stick, FAT32 or exFAT, MBR | `P2E/` in the root | `mass:/P2E/game.elf` |
| Memory card in slot 1 or 2 | `P2E/` in the root (copy with the launcher's file browser; keep the upper-case name `GAME.PAK`) | `mc0:/P2E/game.elf` or `mc1:/...` |
| MMCE (SD2PSX, MemCard PRO2 and similar) | `P2E/` in the root of its SD card | `mmce0:/P2E/game.elf` (slot 1) or `mmce1:/...` (slot 2) |
| Disc | burn `disc/P2E.iso` or `disc/P2ESTREAM.iso`, or load it as your setup allows | boot the disc |
| PC through ps2link | both files in the served folder | `host:game.elf` |

The launcher (for example wLaunchELF, in a version that can read MMCE) is not part of this
repository. A console runs a burned disc only with a modification or a disc-launching
exploit; write down which. Booting from HDD or MX4SIO is not supported.

**MMCE has never run at all**: PCSX2 emulates no such device. Disc images have only booted
in PCSX2. An MMCE device is also a memory card. Saves go to whatever card is in slot 1: with
the MMCE there, to the virtual card it currently presents. Back that card up first.

## Record

Date, operator, console model (SCPH number), region, display and cable, launcher
and version, device and path used, build identifier and hashes from `BUILD.txt`.

## Diagnostic first (P2EDIAG)

- [ ] Compare SHA-256 for both files with BUILD.txt (PowerShell
      `Get-FileHash .\copy-to-device\P2EDIAG\*`). Copy the whole folder to
      a writable USB stick. Keep 4 KiB free. Archive any previous P2EDIAG.TXT.
- [ ] Connect a controller to port 1. Set a comfortable volume. Cold boot
      `mass:/P2EDIAG/diag.elf` (or use host: with both files together).
      This program refuses card, MMCE and disc launch paths.
- [ ] Read the step labels. At each prompt release all buttons, then press
      CROSS for yes, CIRCLE for no, SQUARE if unsure. Eight seconds without
      an answer records UNKNOWN. Check the text, listen for music, then
      look for the platformer picture shown for three seconds.
- [ ] At the card prompt only, press TRIANGLE to query a formatted test card
      in slot 1, or SQUARE to skip. No card files are written. With no fresh
      TRIANGLE press the card drivers stay unloaded.
- [ ] Wait for the report status before resetting. Photograph the summary,
      or the last visible step if stuck. Keep P2EDIAG.TXT beside this
      checklist and BUILD.txt on the host before repeating. PASS on the
      summary means zero failures. Review skipped and unknown steps separately.
      Report write failure is shown on screen and may leave a partial file.
- [ ] Repeat per console, region, cable and USB device. Record unexpected
      silence, noise, unstable video, delays and every failed step.

## Checks

Boot, once per device and per console (Fat and Slim)

- [ ] Cold boot reaches the game. Time from launch to first picture: ____
- [ ] Relaunch from the launcher after a reset works.
- [ ] Two USB sticks or a slow stick: still boots, or shows the error within about 10 s.
- [ ] `GAME.PAK` removed: a readable "Cannot open GAME.PAK" screen with build, device and paths.
- [ ] USB stick pulled right after launch: a readable error, no silent hang.
- [ ] Truncated `GAME.PAK`: a readable error.

MMCE, once per device model and slot

- [ ] `P2E` starts from `mmce0:`, and from `mmce1:` with the device in slot 2.
- [ ] Device model and firmware version: ____
- [ ] Pad works, and keeps working for five minutes of `P2ESTREAM` (device and pad share a bus).
- [ ] `P2ESTREAM`: music has no gaps, also across the level change.
- [ ] `GAME.PAK` removed: "Cannot open GAME.PAK". Note how long it took: ____
- [ ] `P2EGAME` from the device in slot 1: save, power off, load. Note which virtual card holds
      the save and whether the device kept it.
- [ ] `P2EGAME` from slot 2 with an ordinary card in slot 1: the save lands on the ordinary card.
- [ ] Switch the device's virtual card during play, then save: the game carries on and says
      what happened.

Disc, once per burned image and console

- [ ] `P2E.iso` boots to the game. Disc type, brand and boot method: ____
- [ ] Time from launch to first picture: ____
- [ ] `P2ESTREAM.iso`: music has no gaps, also while the next level loads. Note how long the
      level change holds the picture: ____
- [ ] Open the tray while playing: music stops or the game shows an error, without a freeze
      of the console. Note what happens: ____
- [ ] `P2EGAME` burned from your own export (`p2cook export <project> <file.iso> --elf game.elf`):
      memory card saves work after a disc boot.

Streaming (`P2ESTREAM`), once per device

- [ ] Music plays from the start and loops after 40 s without a click or gap.
- [ ] Level 1 to level 2 and back: the music carries on.
- [ ] With the log captured, `underruns=0` and `read_errors=0` in the last `P2E audio` line.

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

- [ ] Title screen: the d-pad moves the highlight between NEW GAME and CONTINUE. Cross on
  CONTINUE with no save shows NO SAVE FOUND; cross on NEW GAME starts the garden.
- [ ] Fireflies rise, wisps patrol and send you back, lanterns light, the gate rises after
      the third, and the exit returns to the title.
- [ ] Touch the well: GAME SAVED appears. Note how long the picture stalls: ____
- [ ] Power off, start again, choose CONTINUE: the lanterns you had lit are still lit.
- [ ] The console's browser shows the save with its title and an icon, not as corrupted.
- [ ] No card, or a full card: COULD NOT SAVE appears and the game carries on.
- [ ] Pull the card during a save, then continue: the previous save still loads.

## Memory and performance

- [ ] With writable media and at least 128 KiB free, hold SELECT+START for
      three seconds. Check that PERF SAVED appears once and clears.
- [ ] Release and press again. Check that the game resumes and the new
      P2EPERF.TXT beside GAME.PAK contains the build ID, ready and memory
      lines, up to 120 perf and 120 present windows in order, then present-total.
      Check report_us after a second capture at least two seconds later.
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
- [ ] 10_field and 11_field_lod

Compare with `docs/BENCHMARKS.md`, whose numbers are from PCSX2.

The game prints `P2E mem`, `P2E heartbeat` and `P2E draw` lines once a second on
the EE console. They are only visible with ps2link or a serial (EE SIO) cable.
If captured, keep the whole log: heap and stack high-water, `scan_us`, `frame_us`
and `dropped` are console measurements that do not exist yet.
