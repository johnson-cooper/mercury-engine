# Physical hardware test checklist

**Nothing in this package has run on a console.** Tick a line only after seeing it
happen on real hardware. Write down failures with a photo of the screen.

## Set up

Copy the whole `P2E` folder (`game.elf` and `GAME.PAK`, side by side) to one of:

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

## Memory and performance

The game prints `P2E mem`, `P2E heartbeat` and `P2E draw` lines once a second on
the EE console. They are only visible with ps2link or a serial (EE SIO) cable.
If captured, keep the whole log: heap and stack high-water, `scan_us`, `frame_us`
and `dropped` are console measurements that do not exist yet.
