<p align="center">
  <img src="branding/icon-256.png" width="140" alt="Mercury Engine">
</p>

<h1 align="center">Mercury Engine</h1>

<p align="center">
  Make PlayStation 2 games on your computer: a visual editor, 2D and 3D, gameplay in C,<br>
  and a native runtime that respects the real console's limits.
</p>

<p align="center">
  <a href="https://johnson-cooper.github.io/mercury-engine/"><b>Website</b></a> &middot;
  <a href="https://github.com/johnson-cooper/mercury-engine/releases/latest"><b>Download</b></a> &middot;
  <a href="https://johnson-cooper.github.io/mercury-engine/getting-started.html"><b>Get started</b></a> &middot;
  <a href="https://johnson-cooper.github.io/mercury-engine/first-2d-game.html"><b>Walkthroughs</b></a>
</p>

![The editor painting a 2D platformer level](website/img/platformer.png)

> [!IMPORTANT]
> **Project status.** This is an early release. Games are tested in the PCSX2 emulator only:
> **nothing has run on a physical PlayStation 2 yet**, and no MMCE device has been tried.
> Emulator results are not hardware results. If you run it on a console, please
> [tell us what happened](https://github.com/johnson-cooper/mercury-engine/issues).

## Contents

- [What it does](#what-it-does)
- [Screenshots](#screenshots)
- [Install](#install)
- [Your first game](#your-first-game)
- [Documentation](#documentation)
- [How it works](#how-it-works)
- [Building from source](#building-from-source)
- [Command line](#command-line)
- [Limits](#limits)
- [Contributing and licensing](#contributing-and-licensing)

## What it does

**Editor** (desktop, not a PS2 program)

- Hierarchy, inspector, viewport with gizmos, asset browser, console, undo/redo, autosave.
- **Play** runs your game inside the editor using the same C runtime as the console.
- **Build and Run** compiles it with [PS2Build](https://ps2build.dev/) and starts it in PCSX2;
  timings from the running game appear in the editor.
- **Model inspector** previews skin clips and shows glTF material inputs and cooked PS2 texture costs.
- **Level tools** show cooked collision and navigation, check spawn and level geometry, and probe runtime paths.
- **Network replication inspector** shows snapshot fields, payload bandwidth, PS2 receive limits and live playtest counters.
- **PS2 budget** window: main, graphics and sound memory, warnings that link to their cause.
- Four themes, saved window layouts, keyboard shortcuts.
- **Extensions**: your own menu commands, file importers and export steps, in C (the editor
  compiles it) or any other language.
- **Easy setup**: a C compiler for your scripts is built in on Windows and Linux, and the editor
  offers to install PS2Build if it is missing.

**2D**: tilemaps with solid, one-way and hazard tiles; sprite sheets; platformer and top-down
players; moving platforms; collectibles, hazards, exits, switches; HUD text in the built-in
font or your own TrueType fonts, with wrapping and alignment.

**Sample games** to start from: a 2D platformer, a first-person level, a scripted 2D game, an
arena shooter with two weapons and bots, a small role-playing game with a village, a dungeon
and real-time or turn-based combat, and a three-lap race against computer drivers.

**Over a network**, through a dedicated server: the arena template takes two to four players,
with movement prediction and lag-compensated rifle shots
([arena](docs/MULTIPLAYER.md#first-person-arena)), and the role-playing template can be played
through by two in co-op ([co-op](docs/MULTIPLAYER.md#co-op-role-playing-game)). A client can be
the desktop program or a PS2 build with the Network feature, which has been run in PCSX2 only,
never on a console. Both games have run for 30 minutes over a deliberately bad link on one
computer. The arena server runs a ready check, countdown, results and a map rotation, with a
configuration file and a bounded log (checked on desktop and in PCSX2). Network racing for one to four people runs on its own server
in the same way.

**3D**: OBJ and glTF/GLB models, including ones with several textures; skinned glTF characters with animation clips, blending, clip
events, joint attachments and root motion, skinned on the CPU; a VU1 renderer with lighting and fog; baked light; levels of detail and
distance culling; first-person collision, doors and triggers; world sectors that load parts of a
level as the camera approaches, without pausing; a panorama sky; and decals placed on walls and
floors.

**Effects**: particle emitters in 2D and 3D, up to 512 particles a scene.

**Vehicles**: arcade cars driven by the pad, the computer or a script; tracks with checkpoints,
laps and lap times; a chase camera. [How to set them up](docs/GAMEPLAY.md).

**Gameplay**: behaviours in C99 with events, timers, object pools, keyframe animation, variables,
save games, health, hit detection, first-person pathfinding, and dialogue, inventory and quests
edited in the editor. No memory is allocated at run time.

**Audio**: WAV to SPU2 ADPCM, streamed music that fades between scenes, and sound effects and loops
with volume, pan, priority, pitch and world position.

**Ship it**: a game folder for USB, memory card or MMCE, or a bootable ISO image.

## Screenshots

| | |
|---|---|
| ![3D editing](website/img/dungeon.png) 3D editing with gizmos and collision volumes | ![First person Play](website/img/dungeon-play.png) Play: the first-person sample |
| ![Scripted game](website/img/lantern-play.png) Lantern Keeper, the scripted sample | ![Budget](website/img/budget.png) PS2 budget: main memory |
| ![Light theme](website/img/light.png) Light theme | ![Extensions](website/img/extensions.png) Extensions |
| ![Setup](website/img/setup.png) Set up your tools: the command is shown before anything runs | ![TrueType text](website/img/fonts.png) TrueType text with wrapping and alignment |
| ![Arena shooter](website/img/arena.png) Foundry Circuit, the arena shooter sample | ![Game data](website/img/gamedata.png) Items, quests and dialogue |
| ![Role-playing game](website/img/rpg.png) The Quiet Bell, the role-playing sample | ![Two players](website/img/arena-net.png) Both players' views of one networked arena match |
| ![Racing game](website/img/racing.png) Sunspur Circuit, the racing sample | ![Co-op](website/img/coop-net.png) Both players' views of the role-playing sample in co-op |

## Install

| System | Download | State |
|---|---|---|
| Windows 10/11, 64-bit | `mercury-engine-<version>-win64.zip` | Developed and tested here |
| Linux, x86-64 | `mercury-engine-<version>-Linux.tar.gz` | Builds, tests and plays; Build and Run untried |
| macOS 13.3 or newer, Apple silicon | `mercury-engine-<version>-Darwin.tar.gz` | Built by CI; not used on a Mac yet |

Get them from [Releases](https://github.com/johnson-cooper/mercury-engine/releases/latest),
unpack anywhere and start `mercury-engine`. On macOS the app is unsigned: run
`xattr -dr com.apple.quarantine mercury-engine.app` first. On Linux,
`./install-desktop-entry.sh` adds it to your application menu.

To make games you also need:

| For | Install |
|---|---|
| Editing, Play and scripts on Windows | nothing else (OpenGL 3.3); the C compiler, [TinyCC](https://repo.or.cz/tinycc.git), comes with the editor |
| Play with scripts on Linux | the C library headers (`libc6-dev` or your distribution's equivalent) |
| Play with scripts on macOS | Apple's Command Line Tools (`xcode-select --install`) |
| Build and Run, export | [PS2Build](https://ps2build.dev/guide/installation) (tested with v2026.11.11) |
| Running the game on your computer | [PCSX2](https://pcsx2.net/) and a BIOS **dumped from your own console**, with HostFs enabled |

When something is missing the editor says so and offers to install it (all but PCSX2). It shows
the exact command first and runs nothing until you press **Install**.

No BIOS, Sony SDK material or commercial game content is included or ever will be.

## Your first game

1. Start the editor. In the welcome window type a name, choose an empty folder, pick
   **2D platformer (sample game)** and press **Create**.
2. Press **Play**. Arrows or WASD move, Space jumps, Esc stops. A gamepad works too.
3. Click **Level** in the Hierarchy, press **B**, pick a tile and paint.
4. Press **Build and Run** (F5) to try it in PCSX2.
5. **Build > Export game folder...** to put it on a USB stick.

Full walkthroughs: [2D](https://johnson-cooper.github.io/mercury-engine/first-2d-game.html),
[3D](https://johnson-cooper.github.io/mercury-engine/first-3d-level.html),
[scripting](https://johnson-cooper.github.io/mercury-engine/first-script.html),
[console](https://johnson-cooper.github.io/mercury-engine/play-on-console.html).

A behaviour looks like this:

```c
#include "p2e/game.h"

static void coin_contact(P2eWorld *w, P2eScript *self, int entered)
{
    if (!entered) return;
    p2e_set_var(w, 0, p2e_var(w, 0) + (int32_t)self->param[0]);
    p2e_play_sound(w, self->ref);
    p2e_despawn(w, self->entity);
}

P2E_REGISTER({.name = "coin", .contact = coin_contact});
```

## Documentation

The [website manual](https://johnson-cooper.github.io/mercury-engine/) includes
[sample walkthroughs](website/pages/first-2d-game.md), the [editor manual](website/pages/editor-manual.md),
a [native C API reference](https://johnson-cooper.github.io/mercury-engine/scripting-reference.html),
[cooker commands](website/pages/cooker-reference.md) and a [gameplay cookbook](website/pages/cookbook.md).

| Read | For |
|---|---|
| [Getting started](docs/GETTING_STARTED.md) | Setup, projects, assets, scenes, testing, export |
| [Tutorials](docs/TUTORIALS.md) | Platformer, top-down RPG, 3D, Blender, textures, sound, menus |
| [Gameplay programming](docs/GAMEPLAY.md) | The C interface, lifecycle, limits |
| [Asset pipeline](docs/ASSET_PIPELINE.md) | Import formats and cooking |
| [Audio](docs/AUDIO.md) | Sound and streamed music |
| [PS2 budget tools](docs/BUDGET_TOOLS.md) | Reading memory figures, warnings, profiler |
| [Extensions](docs/EXTENSIONS.md) | Adding commands, importers and export steps |
| [Desktop, emulator, console](docs/PLATFORMS_AND_TIPS.md) | What differs, and advice |
| [Hardware validation](docs/HARDWARE_VALIDATION.md) | The first run on a console |

For people working on the engine: [architecture](docs/ARCHITECTURE.md),
[interface contracts](docs/INTERFACE_CONTRACTS.md), [rendering](docs/RENDERING_ARCHITECTURE.md),
[memory budgets](docs/MEMORY_BUDGETS.md), [build system](docs/BUILD_SYSTEM.md),
[testing](docs/TESTING.md), [desktop netplay](docs/MULTIPLAYER.md), [benchmarks](docs/BENCHMARKS.md), [roadmap](docs/ROADMAP.md),
[known issues](KNOWN_ISSUES.md), [status](DEVELOPMENT_STATUS.md), [changelog](CHANGELOG.md).

## How it works

```
 project (JSON + your files)
        |
   editor / p2cook  ---->  GAME.PAK  (cooked scenes, textures, meshes, sound)
        |                      |
        | Play                 | loaded by
        v                      v
 portable C runtime      the same runtime + PS2 renderer, audio, pad, storage  ----> GAME.ELF
 (runtime/common)        (runtime/ps2, built by PS2Build)
```

| Folder | Holds |
|---|---|
| `runtime/common` | The portable runtime: world, gameplay, cooked format. No allocation |
| `runtime/ps2` | EE renderer and VU1 program, IOP audio module, storage, pad, profiler |
| `tools/asset_cooker` | Project files, importers, cooker, budget analysis, export (`p2cook`) |
| `editor` | The desktop editor (SDL3, Dear ImGui, ImGuizmo, OpenGL) |
| `samples` | The scripted sample game and example extensions |
| `tests` | Unit tests and PCSX2 tests |
| `website` | The project website |

PS2Build is the only PS2 build system; CMake builds only desktop programs.

## Building from source

CMake 3.24 or newer and a C++20 compiler. Dependencies are downloaded at pinned versions.

```text
git clone https://github.com/johnson-cooper/mercury-engine
cd mercury-engine
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

The editor is `build/editor/Release/mercury-engine.exe` on Windows and
`build/editor/mercury-engine` on Linux. Make an archive with `cpack -C Release` inside `build/`.
On Linux, install SDL's
[build dependencies](https://github.com/libsdl-org/SDL/blob/release-3.4.x/docs/README-linux.md)
first.

Options: `-DP2E_BUILD_EDITOR=OFF` (tools and tests only), `-DP2E_ASAN=ON` (AddressSanitizer).

The PS2 runtime alone, on a machine with PS2Build:

```text
cd runtime/ps2
ps2build build --toolchain gcc -o build/gcc
```

## Command line

```text
p2cook new <folder> <name> [platformer|firstperson|gameplay|arena|rpg|benchmark]
p2cook cook <project.p2proj> <GAME.PAK> [scene]
p2cook budget <project.p2proj> [scene]
p2cook export <project.p2proj> <folder or .iso> --elf <game.elf>
p2cook export-server <project.p2proj> <folder>

mercury-engine <project.p2proj> --export <folder or file.iso>
mercury-engine <project.p2proj> --screenshot out.png [--play] [--scene scenes/name.p2scene]
mercury-engine <project.p2proj> --play-clients N [--screenshot out.png]
```

For Arena and RPG projects with **Network** enabled, choose **Play → Play with 2 clients**
to open a local server and two desktop clients. Arena supports up to four clients. See
[MULTIPLAYER.md](docs/MULTIPLAYER.md#playtest-from-the-editor) for the playtest controls.

Use **Export... → Dedicated server folder...** or `p2cook export-server project.p2proj server-folder`
to package the host server, `GAME.PAK`, configuration, and a hosting README.


For `p2cook export`, use PS2Build to build a PAK 14 runtime with the project's
features and scripts linked in. Keep the ELF's section
table and `.p2e_pak` compatibility section. CLI export checks the PAK version and
required content modules before writing a folder or ISO. You can recook existing
source projects, but keep each older PAK with its original ELF.

## Limits

The console has 32 MiB of main memory, 4 MiB of graphics memory and 2 MiB of sound memory, and
the engine does not pretend otherwise. One scene's textures must fit about 1.27 MiB together;
resident data plus one scene must fit 9 MiB; one scene is one loading unit. The cooker stops a
build that does not fit and says why. See [known issues](KNOWN_ISSUES.md) for what is missing.

## Contributing and licensing

Bug reports, console test results and pull requests are welcome on
[GitHub](https://github.com/johnson-cooper/mercury-engine/issues).

Mercury Engine is under the [Mozilla Public License 2.0](LICENSE); the samples and template
content are [CC0](samples/LICENSE). **Games you make are yours**, closed source and commercial if
you like. Ship the `LICENSES.TXT` that export writes: it carries the notices for the engine's
runtime and the PS2SDK components inside your game. Changes you make to engine files are shared
under the same license. Details: [licensing](docs/LICENSING.md). Dependencies keep their own
licenses: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Mercury Engine is an independent homebrew project. It is not affiliated with, endorsed by or
sponsored by Sony Interactive Entertainment. "PlayStation" is a trademark of its owner.
