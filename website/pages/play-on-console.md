# Play it on a PS2

**Verified with** the installed editor and cooker at `6a2a8be`: exported the platformer with
PS2Build v2026.11.11, rebuilt its folder and ISO through the cooker with the same ELF, and
booted both exports in PCSX2. Existing USB and memory card coverage is recorded below.
These paths were tested in the PCSX2 emulator only; not yet run on a console.

> **Be aware:** this engine has been tested in the PCSX2 emulator only. No game has yet run on a
> physical console. If you try it, please
> [tell us what happened](https://github.com/johnson-cooper/mercury-engine/issues), good or bad.

You need a console that can start homebrew (for example with FreeMcBoot or FreeHDBoot). Setting
that up is outside this project.

## Export

**Build > Export game folder...** writes four files:

| File | What it is |
|---|---|
| `GAME.ELF` | the program |
| `GAME.PAK` | your game's scenes, art and sound; keep it beside the ELF |
| `LICENSES.TXT` | licenses of the SDK parts in the program; keep it with the game |
| `README.TXT` | how to start it |

**Build > Export ISO image...** writes a bootable disc image instead.

## Ways to start it

| From | How | Tested |
|---|---|---|
| USB stick (FAT32) | copy the folder, start `GAME.ELF` from your launcher | PCSX2 only |
| Memory card | copy the folder with your file manager | PCSX2 only |
| MMCE (SD2PSX, MemCard PRO2) | copy to the device's SD card, start `mmce0:/<folder>/GAME.ELF` (slot 1) or `mmce1:/...` (slot 2) | **never run**: PCSX2 does not emulate these devices |
| Disc or disc loader | use the ISO | PCSX2 only |

Saves go to the memory card in slot 1.

## The first time

Use the hardware test package and record sheet described in
[Hardware validation](hardware-validation.html): it checks boot, picture, pad, sound, saves and
speed in a set order.

## If something goes wrong

The game says what failed on screen. If it stops with a crash screen, photograph it and include
it in your report. **SELECT+START** writes `P2EPERF.TXT` with timings beside the game.
