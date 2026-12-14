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

Create a project (the 2D platformer template is a playable sample), edit the scene, press
**Play** (arrows or WASD move, Space jumps, Esc stops; a gamepad works too), then
**Build and Run**. Set the emulator with
*Build > Set PCSX2 executable* and enable HostFs in PCSX2.

Docs: [architecture](docs/ARCHITECTURE.md), [contracts](docs/INTERFACE_CONTRACTS.md),
[build](docs/BUILD_SYSTEM.md), [emulator instances](docs/EMULATOR_INSTANCES.md),
[roadmap](docs/ROADMAP.md).
