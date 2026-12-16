# Getting started

From nothing to a game on a PlayStation 2, in ten steps. Tutorials for particular kinds of game
are in [TUTORIALS.md](TUTORIALS.md); how the desktop, the emulator and a console differ is in
[PLATFORMS_AND_TIPS.md](PLATFORMS_AND_TIPS.md).

**Nothing has been run on a real console yet**: steps that concern hardware say so.

| Your computer | State of the editor |
|---|---|
| Windows 10 or 11, 64-bit | What the project is developed and tested on |
| Linux (x86-64) | Builds, passes its tests and plays projects; **Build and Run** has not been tried |
| macOS 13.3 or newer, Apple silicon | Built by continuous integration; nobody has used it on a Mac yet |

## 1. Install the editor

Download from the [releases page](https://github.com/johnson-cooper/mercury-engine/releases/latest).

- **Windows:** unpack the ZIP anywhere and run `mercury-engine.exe`.
- **Linux:** unpack the archive and run `./mercury-engine`. `./install-desktop-entry.sh` adds it to
  your application menu.
- **macOS:** unpack and open `mercury-engine.app`. The app is not signed, so macOS will refuse it
  until you run `xattr -dr com.apple.quarantine mercury-engine.app`.

The editor needs OpenGL 3.3. It is not a PS2 program and contains no PS2 SDK.

To build it from source instead you need CMake 3.24 or newer and a C++20 compiler (on Windows,
Visual Studio 2022 Build Tools):

```text
git clone https://github.com/johnson-cooper/mercury-engine
cd mercury-engine
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

The first configure downloads the libraries the editor uses, and on Windows and Linux the build
also compiles TinyCC (Linux needs `make` for that).

The program is `build/editor/Release/mercury-engine.exe` on Windows, `build/editor/mercury-engine`
on Linux. `cpack -C Release`, run in `build/`, makes the archive. On Linux, SDL needs the development
packages listed in its
[README-linux](https://github.com/libsdl-org/SDL/blob/release-3.4.x/docs/README-linux.md).

## 2. Set up PS2Build

PS2Build compiles your game for the console. If it is missing, the editor opens
**Set up your tools** when it starts (also under **Help**). It shows PS2Build's own install
command; press **Install** to run it, and follow it in that window or the Console. The download
is large. Nothing is installed without that press.

To install it yourself instead, follow <https://ps2build.dev/guide/installation>; on Windows:

```text
irm https://ps2build.dev/install.ps1 | iex
```

This engine is tested with v2026.11.11. If the editor cannot find it, set `P2E_PS2BUILD` to the
full path of `ps2build.exe`.

**Scripts** need no setup on Windows: the editor comes with a small C compiler,
[TinyCC](https://repo.or.cz/tinycc.git), which Play uses. On Linux it also needs your
distribution's C library headers (`libc6-dev`, `glibc-devel`), and on macOS the editor uses
Apple's compiler from `xcode-select --install`; the setup window offers either. `MERCURY_CC`
names another GCC-style compiler to use instead.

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

**Features.** File > Project features lists the optional parts of the engine: 2D, 3D, audio,
streamed music, saving, MMCE boot. Content that needs a part you turn off does not cook, and the
message names it. Build and Run and Export leave the turned-off parts out of the console program,
except 2D, which the renderer always needs. New projects start with everything on; the templates
turn 3D off where they do not use it.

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
- **Extensions**: your own commands and file importers, in any language. See
  [EXTENSIONS.md](EXTENSIONS.md).
- **Help**: documentation, keyboard shortcuts, the log folder and the version.

## When something goes wrong

| Symptom | Try |
|---|---|
| "Cannot run PS2Build" | `ps2build version` in a new terminal; set `P2E_PS2BUILD` |
| The game starts and says it cannot open `GAME.PAK` | Enable HostFs in PCSX2; on a console, keep `GAME.PAK` beside `GAME.ELF` |
| "The scene exceeds PS2 limits" | PS2 Budget > Warnings: each line links to the cause |
| Play does nothing on a scripted project | The Console shows the compiler's errors |
| The project did not save before a crash | Reopen it: the editor offers the autosave |
| The editor closed unexpectedly | **Help > Open the log folder**: `editor.previous.log` |
| A project from an older version | It is upgraded when opened; the old file is kept as `.bak` |

## Text and fonts

Import a `.ttf` file you trust in the Assets panel, then select it in a Text component's
Font picker. Line height is in canvas pixels. Set a wrap width to fit words
inside a box. Use zero to keep explicit line breaks only. Center and right
alignment use the box when wrapping is enabled and the entity position as
their anchor otherwise. The Game view uses the same layout as the exported game.

The cooker packs the characters used by a scene, including digits and a minus
sign when the text expands variables. `{c}` shows collectibles collected,
`{t}` shows the total and `{vN}` shows game variable N. Each text can use up to
127 UTF-8 bytes. Each font used by a scene has one indexed atlas up to 256 by
256 pixels and 512 glyphs. Text layout supports left-to-right text without
kerning or shaping. The runtime displays a question mark for invalid or
unavailable characters.

Choose Built-in bitmap to use the original square glyphs and uppercase display.
The bitmap font displays the first 31 bytes of the source string.
The TrueType importer checks common file damage. Some malformed fonts can still crash the cooker or editor.
