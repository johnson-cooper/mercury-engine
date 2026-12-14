# PS2 engine (unnamed)

A desktop editor and native PlayStation 2 runtime built on [PS2Build](https://ps2build.dev/).
Early development. See `DEVELOPMENT_STATUS.md` for what works.

## Try it (Windows)

Requires Visual Studio 2022 Build Tools, CMake 3.24+, PS2Build on `PATH`, and your own PCSX2
with a BIOS you dumped.

```text
cmake -S . -B build
cmake --build build --config Debug
build\editor\Debug\p2e_editor.exe
```

Create a project (the 2D platformer and the 3D first-person templates are playable samples),
edit the scene, press **Play** (Esc stops; a gamepad works too. 2D: arrows or WASD move, Space
jumps. First person: WASD walks, arrows look, Space jumps, E uses), then
**Build and Run**. Set the emulator with
*Build > Set PCSX2 executable* and enable HostFs in PCSX2.

The **PS2 Budget** window shows what the project costs (EE, GS and SPU2 memory), lists problems
with a link to the object or texture, and plots what the running game reports. See
[budget tools](docs/BUDGET_TOOLS.md).

New here: [getting started](docs/GETTING_STARTED.md), [tutorials](docs/TUTORIALS.md),
[desktop, emulator and console differences](docs/PLATFORMS_AND_TIPS.md).

Docs: [architecture](docs/ARCHITECTURE.md), [contracts](docs/INTERFACE_CONTRACTS.md),
[build](docs/BUILD_SYSTEM.md), [emulator instances](docs/EMULATOR_INSTANCES.md),
[roadmap](docs/ROADMAP.md).
