# Packaging and distribution

## What you can export

| Output | Command |
|---|---|
| Game folder (`GAME.ELF`, `GAME_UNSTRIPPED.ELF`, `GAME.PAK`, `LICENSES.TXT`, `README.TXT`) | **Build > Export game folder...** |
| ISO (`GAME.ELF`, `GAME_DBG.ELF`, `GAME.PAK`, `SYSTEM.CNF`, `LICENSES.TXT`, `README.TXT`) | **Build > Export ISO image...** |
| Data only | **Build > Export cooked data (GAME.PAK)** |
| Dedicated server | **Export... > Dedicated server folder...** |

When building through PS2Build, the editor strips the EE ELF with `mips64r5900el-ps2-elf-strip --strip-all`
into `GAME.ELF` (smaller, faster to load on console) and includes the unstripped debug ELF alongside it
(`GAME_UNSTRIPPED.ELF` in folders, `GAME_DBG.ELF` inside ISO 9660 images) for PCSX2/GDB debugging.

CLI: `p2cook export <project.p2proj> <folder or .iso> --elf <game.elf> [--unstripped <debug.elf>]` and `p2cook export-server <project.p2proj> <folder>`.
The ELF must match the PAK version, enabled features and your scripts.

## Steps

1. Run `p2cook budget` and fix errors (the cooker refuses over-limit exports).
2. Build with PS2Build (**F5** or **Build**); see [Play it on a PS2](play-on-console.html).
3. Export. Check the folder holds the four files.
4. Keep `LICENSES.TXT` with the game. Read [Licensing](licensing.html).
5. Test in PCSX2 first. Console launch is unverified.

## Do not ship

BIOS images, Sony SDK material and assets you do not own.

## Desktop builds

The editor and tools are distributed as `mercury-engine-<version>-win64.zip` (see the README). There is no installer for your game on desktop; Mercury targets the PS2.

## Verification

From the play-on-console page and the cooker reference. The platformer export to folder and ISO booted in PCSX2 per the earlier record; no console run.

## Next

[Hardware validation](hardware-validation.html).
