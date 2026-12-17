# Third-party notices

Fetched at configure time; not stored in this repository. License texts are in each source.

| Component | Version / commit | License | Used by |
|---|---|---|---|
| [SDL](https://github.com/libsdl-org/SDL) | release-3.4.22, `4efb4a0d` | Zlib | Editor |
| [Dear ImGui](https://github.com/ocornut/imgui) | v1.93.1-docking, `d0c9a5b2` | MIT | Editor |
| [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) | `5b473bc3` | MIT | Editor |
| Roboto Medium, by Christian Robertson (from Dear ImGui `misc/fonts`) | as Dear ImGui | Apache-2.0 | Editor interface font, copied beside the program |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0 | MIT | Cooker, editor |
| [stb](https://github.com/nothings/stb) (`stb_image`, `stb_image_write`, `stb_truetype`) | `21866938` | Public domain or MIT | Cooker, editor |
| [cgltf](https://github.com/jkuhlmann/cgltf) | v1.15, `360db1a9` | MIT | Cooker |

The editor ships [TinyCC](https://repo.or.cz/tinycc.git) (commit `1ee24ceb4be6d75f8056ab3b23564a2250b824ca`
from the [GitHub mirror](https://github.com/TinyCC/tinycc), LGPL-2.1, unmodified) in `tcc/`, on
Windows and Linux. It is a separate program that compiles project scripts and C extensions on
your computer; no part of it goes into a PS2 game. Its license is `licenses/TinyCC-LGPL-2.1.txt`
and its source is attached to each release. On Windows the build adds a manifest to `tcc.exe`
so that it accepts any folder name.

PS2 runtime libraries come from the installed PS2Build SDK (PS2SDK, AFL-2.0); see
`docs/BUILD_SYSTEM.md`. Exported ELFs also embed PS2SDK's `libsd.irx` (AFL-2.0); see
`docs/LICENSING.md`.

For booting from USB, exported ELFs embed PS2SDK's `iomanX.irx`, `bdm.irx`, `bdmfs_fatfs.irx`,
`usbd.irx` and `usbmass_bd.irx`, unmodified (AFL-2.0). `bdmfs_fatfs.irx` contains ChaN's FatFs
R0.16, under a one-clause BSD-style license that binds source redistribution only. Hashes are
in `docs/LICENSING.md`.

For booting from an MMCE device, exported ELFs embed PS2SDK's `sio2man.irx`, `padman.irx`,
`mcman.irx` and `mcserv.irx` (AFL-2.0) and `mmceman.irx` from the PS2Build package
`world/mmceman` ([ps2-mmce/mmceman](https://github.com/ps2-mmce/mmceman), MIT, Copyright (c)
2024 MMCE Authors), all unmodified. The mmceman license text ships with exported games. For
disc boots they link PS2SDK's `libcdvd` (AFL-2.0). Hashes are in `docs/LICENSING.md`.

A game built with the Network feature also embeds PS2SDK's `ps2dev9.irx`, `netman.irx` and
`smap.irx` (AFL-2.0), and links its `netman` library (AFL-2.0) and `ps2ip`, which is lwIP under
a BSD license (Copyright (c) 2001-2004 Swedish Institute of Computer Science). An export adds
the lwIP text to the game's `LICENSES.TXT`.

The font cooking fixture includes the unmodified Roboto Medium TTF from Dear ImGui
commit `144727fa` (the target of the pinned tag object `d0c9a5b2`), at
`tests/fixtures/fonts/Roboto-Medium.ttf`. Copyright 2011 Google Inc.
The font is licensed under [Apache License 2.0](licenses/Apache-2.0.txt).

No third-party source has been modified.
