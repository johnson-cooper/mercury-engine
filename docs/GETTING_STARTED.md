# Getting started

From nothing to a game on a PlayStation 2, in ten steps. Tutorials for particular kinds of game
are in [TUTORIALS.md](TUTORIALS.md); how the desktop, the emulator and a console differ is in
[PLATFORMS_AND_TIPS.md](PLATFORMS_AND_TIPS.md).

Everything here has been used on **Windows**. macOS and Linux are intended but not yet built.
**Nothing has been run on a real console yet**: steps that concern hardware say so.

## 1. Install the editor

Either unpack `p2e-editor-<version>-win64.zip` anywhere and run `p2e_editor.exe`, or build it
from source (Visual Studio 2022 Build Tools and CMake 3.24 or newer):

```text
cmake -S . -B build
cmake --build build --config Release
build\editor\Release\p2e_editor.exe
```

To make the ZIP yourself: `cd build`, then `cpack -C Release`.

The editor needs OpenGL 3.3. It is not a PS2 program and contains no PS2 SDK.

## 2. Set up PS2Build

PS2Build compiles your game for the console. Install it as described at
<https://ps2build.dev/guide/installation>; on Windows:

```text
irm https://ps2build.dev/install.ps1 | iex
```

Open a new terminal and check that `ps2build version` answers. This engine is tested with
v2026.11.11. If the editor cannot find it, set `P2E_PS2BUILD` to the full path of `ps2build.exe`.

If your project has scripts, **Play** also needs a C compiler on your computer and `cmake` on
`PATH` (Visual Studio Build Tools provide both; `P2E_CMAKE` overrides the CMake used).

## 3. Set up PCSX2

You need [PCSX2](https://pcsx2.net/) and a BIOS dumped from your own console. This project
ships neither.

1. In PCSX2, enable **HostFs** (the game reads `GAME.PAK` from your disk through it) and, to see
   the game's messages in the editor, the **EE console** log.
2. In the editor, **Build > Set PCSX2 executable...**.

Do not raise the emulator's memory or enable speed hacks to make a game fit or run: the console
will not have them.

## 4. Create a project

The first window offers templates. The playable ones are the quickest way to learn:

| Template | What you get |
|---|---|
| 2D platformer | Two levels, a player, collectibles, hazards, sound |
| 3D first-person | A walkable 3D level with collision, lights and fog |
| Scripted 2D game | *Lantern Keeper*: menu, saving, scripts in C |
| Empty 3D scene | A camera and a cube |
| Benchmark scenes | For measuring, not for learning |

A project is a folder: `project.p2proj`, `scenes/`, `assets/`, and optionally `scripts/` and
`prefabs/`. All of it is text or your own files, so it suits version control. `.build/` inside
it is generated and can be deleted.

## 5. Import assets

Drag files onto the window or use **File > Import asset...**: PNG, BMP, TGA or JPEG images; OBJ,
glTF or GLB models; PCM WAV sounds. The file is copied into `assets/`. Sizes and formats that
suit the console are described in [TUTORIALS.md](TUTORIALS.md#ps2-friendly-textures).

## 6. Make a scene

- **Scene > New 2D scene** or **New 3D scene**.
- Add objects with **Add** above the Hierarchy. Select one to edit it in the Inspector; **Add
  component** gives it behaviour (sprite, mesh, collider, trigger, script, ...).
- 2D: drag sprites in the Viewport; select a tilemap to paint it (B paint, E erase, R fill).
- 3D: right-drag turns the view; W, E and R choose move, rotate and scale.
- **Scene > Make this the startup scene** chooses where the game begins.

Watch the status bar and the **PS2 Budget** window: they say what the scene costs while you work.

## 7. Add gameplay

Players, moving platforms, collectibles, hazards, exits, switches and cameras are components and
need no code. For anything else, write C behaviours in `scripts/`: see
[GAMEPLAY.md](GAMEPLAY.md).

## 8. Test on the desktop

Press **Play**. A gamepad works, or the keyboard: 2D uses arrows or WASD and Space; first person
uses WASD to walk, arrows to look, Space to jump and E to use. Esc stops.

Play runs the same runtime code as the console, but draws with your PC's GPU. It shows rules and
layout correctly, not speed.

## 9. Test in PCSX2

**Build and Run** (F5) cooks the assets, builds the PS2 program with PS2Build and starts it in
PCSX2. The first build takes longer than later ones. Compiler errors appear in the Console; the
running game's frame times appear in the PS2 Budget window under **Profiler**.

## 10. Export to a PlayStation 2

**Build > Export game folder...** writes `GAME.ELF`, `GAME.PAK`, `README.TXT` and
`LICENSES.TXT`. Copy the folder's files to one place on a USB stick or memory card and start
`GAME.ELF` from your homebrew launcher. Running homebrew needs a way to start unsigned programs
(for example FreeMcBoot or FreeHDBoot); setting that up is outside this project.

**MMCE devices** (SD2PSX, MemCard PRO2 and similar): copy the folder to the device's SD card and
start `mmce0:/<folder>/GAME.ELF` (slot 1) or `mmce1:/<folder>/GAME.ELF` (slot 2). Saves always
use slot 1. **No MMCE file access has run anywhere**: PCSX2 does not emulate these devices, so
this waits for a console.

**Build > Export ISO image...** writes a bootable disc image for emulators and for consoles able
to start burned or virtual discs.

USB, memory card and ISO boots have been started in PCSX2 only. Before you share an exported game, read
[LICENSING.md](LICENSING.md): `LICENSES.TXT` must travel with it.

Follow [HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md) for the first run on your console, and
please record what happens.

## The editor window

- **View > Theme**: Graphite (default), Midnight, Light, High contrast.
- **View > Layout**: Default, Outliner right, Large viewport, Profiling, or your own saved ones.
  Drag panel tabs to rearrange them; close and reopen them from the View menu.

## When something goes wrong

| Symptom | Try |
|---|---|
| "Cannot run PS2Build" | `ps2build version` in a new terminal; set `P2E_PS2BUILD` |
| The game starts and says it cannot open `GAME.PAK` | Enable HostFs in PCSX2; on a console, keep `GAME.PAK` beside `GAME.ELF` |
| "The scene exceeds PS2 limits" | PS2 Budget > Warnings: each line links to the cause |
| Play does nothing on a scripted project | The Console shows the compiler's errors |
| The project did not save before a crash | Reopen it: the editor offers the autosave |
