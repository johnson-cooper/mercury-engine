# Licensing

## Engine license: Mozilla Public License 2.0

Mercury Engine is under the [MPL 2.0](../LICENSE) (chosen by the owner, 2026-12-14). In short,
and the license text is what counts:

- **Your game is yours.** Your scripts, art, sound and scenes may stay closed and be sold.
- **Exports are already covered.** A game contains the engine's runtime, and MPL asks that
  players be told where its source is. Every export writes that into `LICENSES.TXT`: ship the
  file with the game and there is nothing else to do.
- **Changes to engine files are shared.** If you change a file of the engine and give it to
  others, as source or inside a game, that file stays under MPL and its source must be
  available to them. Files you add are your own.

**Samples and template content are CC0** ([samples/LICENSE](../samples/LICENSE)): the sample
scripts and extensions, and the scenes, scripts, art and sound that a project template writes
into your project. Use them without any condition.

This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy
of the MPL was not distributed with a file, You can obtain one at https://mozilla.org/MPL/2.0/.
That notice applies to every file in this repository except `samples/` (CC0, above) and
third-party material listed in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

## Policy

- Permissive dependencies only in the code of the editor, cooker and runtime.
- One exception ships beside the editor: TinyCC (LGPL-2.1), unmodified, as a separate program
  with its license and source. None of it is linked into the editor or goes into a PS2 game.
- GPL and LGPL code is studied, never copied. This includes the owner's own reference ports
  (GPL-2.0/3.0, some derived from third-party code), Blender, UPBGE and ps2gl. Reusing the
  owner's own code would need the owner to confirm sole authorship and relicense it.
- No code from a reference is copied without recording repository, commit, license and file.
  So far **no reference code has been copied**.
- No BIOS, commercial assets or Sony SDK material in the repository. `.emu/` (which holds a
  BIOS copy) is git-ignored.

Dependencies and versions: [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md). Reference
license findings: [research/ps2-references.md](research/ps2-references.md) and
[research/editor-references.md](research/editor-references.md).

The exported ELF links PS2Build SDK components (PS2SDK under AFL-2.0). Exports carry them as
`LICENSES.TXT`, copied from the installed PS2Build; the export warns when it cannot find them.
The editor package carries the license texts of its own dependencies in `licenses/`.

### PS2 audio

Checked in the installed PS2Build suite (sdk-core v2026.11.11, `package.yaml` of each
package). Details: [AUDIO.md](AUDIO.md).

| Component | License | Use |
|---|---|---|
| PS2SDK `libsd.irx` (`core/libsd`, SHA-256 `9f3f53e1c2ce041f…`) | AFL-2.0 | Embedded in the ELF, unmodified |
| PS2SDK `libpatches` (`core/patches`) | AFL-2.0 | Linked into the ELF |
| `p2audio.irx` (`runtime/ps2/iop`) | This engine | Embedded in the ELF |
| `audsrv` (`world/audsrv`) | LGPL-2.0 | **Not used** |
| `rom0:LIBSD` | Console ROM | **Not used** |

### PS2 boot and storage

Checked in sdk-core v2026.11.11: `package.yaml` of each package, and the sources
at `ps2build/sdk-core` commit `053450c3f2dc`. No copyleft module is used and no
source was copied.

| Component (SHA-256 prefix) | License | Use |
|---|---|---|
| PS2SDK `iomanX.irx` (`3bfd8fd11263c8e7`) | AFL-2.0 | Embedded, unmodified, for `mass:` |
| PS2SDK `bdm.irx` (`1d8e91ea232061e8`) | AFL-2.0 (no per-file headers) | Embedded, unmodified |
| PS2SDK `bdmfs_fatfs.irx` (`e859702353b3d980`) | AFL-2.0; contains ChaN's FatFs R0.16, a one-clause BSD-style license that binds source redistribution only | Embedded, unmodified |
| PS2SDK `usbd.irx` (`9d7be9d52942cdbb`) | AFL-2.0 | Embedded, unmodified |
| PS2SDK `usbmass_bd.irx` (`5db82be1da10e4f6`) | AFL-2.0 (no per-file headers) | Embedded, unmodified |
| `rom0:SIO2MAN`, `rom0:PADMAN`, `rom0:MCMAN`, `rom0:MCSERV` | Console ROM | Loaded from the console, never distributed |
| PS2SDK `sio2man.irx` (`10be5da0509f3019`) | AFL-2.0 | Embedded, unmodified, for MMCE boots |
| PS2SDK `padman.irx` (`b37b7da91b58fc01`) | AFL-2.0 | Embedded, unmodified, for MMCE boots |
| PS2SDK `mcman.irx` (`bfaa659161df3ee3`) | AFL-2.0 | Embedded, unmodified, for MMCE boots |
| PS2SDK `mcserv.irx` (`9f1b2ee6eb5f7c1f`) | AFL-2.0 | Embedded, unmodified, for MMCE boots |
| `world/mmceman` `mmceman.irx` (`1675c89c7f245028`) | MIT, Copyright (c) 2024 MMCE Authors | Embedded, unmodified |
| PS2SDK `libcdvd` | AFL-2.0 | Linked into the ELF |
| PS2SDK `ps2dev9.irx` (`37dd2fe892056041`) | AFL-2.0 | Embedded, unmodified, only with the network feature |
| PS2SDK `netman.irx` (`e40690c30198d16c`) and EE `netman` library | AFL-2.0 | Embedded and linked, only with the network feature |
| PS2SDK `smap.irx` (`dc81e511c1eb9aeb`) | AFL-2.0 | Embedded, unmodified, only with the network feature |
| PS2SDK `ps2ip` (EE lwIP) | BSD-3-Clause, Copyright (c) 2001-2004 Swedish Institute of Computer Science | Linked into the ELF, only with the network feature. Its text goes into the exported `LICENSES.TXT` |

`mmceman` upstream: [ps2-mmce/mmceman](https://github.com/ps2-mmce/mmceman), MIT,
studied at `7ce3d72b0488396a90b6048a74ccb49dc100d672`. No source was copied.
Its MIT text must ship with every exported game.

The hardware test package includes the PS2SDK and mmceman license texts, and so
does `p2cook export`.

The development-only PCSX2 tooling patches a **local copy** of a GPL emulator build. Nothing
from PCSX2 is stored or distributed by this repository.
