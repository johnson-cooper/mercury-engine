# Editor and engine references

Inspected 2026-12-13. "Source" means files were cloned and read in part; "Metadata" means only
license, activity and head commit were checked. Nothing was copied.

## Source inspected

| Project | Commit | License | Finding |
|---|---|---|---|
| [tyraX](https://github.com/doctorspider42/tyraX) | `56498049fcc7` | Apache-2.0 + exception | The closest existing product: C++20, patched ImGui docking, GLFW, OpenGL; Windows/Linux/macOS; broad 3D features; per-object JSON files to avoid merge conflicts; viewport mimicking GS output. Uses PS2DEV + OpenVCL, not PS2Build. Very large files (`templates.cpp` ~39k lines, `app.cpp` ~23k) generating game source. **Adopt ideas, do not fork.** |
| [R2Engine](https://github.com/Rider-UwU-Black/R2Engine) | `9872e6be865c` | MIT | C# editor and hub with desktop player and C PS2 runtime (~5.4k lines in one file). Windows only; PS2 builds through WSL. Confirms the cook-and-stage workflow |
| [Rebax](https://github.com/PS2HomeDeveloper/Rebax) | `2a290b4ad36a` | MPL-2.0 | C editor with per-platform exporters that orchestrate compilers itself. PS2 tested on hardware per its README (not verified here) |
| [PS2-Engine](https://github.com/nicholas477/PS2-Engine) | `2e6fe6afe4dd` | MIT | Small runtime plus mesh converter and manifest generator; no editor |
| [ps2-forge](https://github.com/Ijtihed/ps2-forge) | `02d1b7b4a9ed` | MIT | Single-header mini engine; no editor. Targets the Play! emulator and hardware per README |

## Metadata only

Not yet studied at source level; no design claim here rests on them.

| Project | Commit | License (GitHub detection) |
|---|---|---|
| godot | `f2547cfeeaad` | MIT |
| blender | `19b49268ac05` | GPL (reported as other) |
| UPBGE | `1218c36b2b35` | GPL (reported as other) |
| o3de | `d42f9c542f48` | other |
| WickedEngine | `42f03d3b89ad` | MIT |
| FlaxEngine | `eabe11437e16` | custom |
| defold | `d767b4c561e2` | custom |
| urho3d | `e0ce107356b2` | MIT, archived |
| panda3d | `ec9ea0a93a7d` | other |
| cocos2d-x | `7a5282a301a1` | not detected |
| Torque3D | `9521d4361aa5` | other |
| ezEngine | `ee325b3f1751` | MIT |
| raylib | `1afdde72024e` | Zlib |
| ogre-next | `555c5e7fd2f7` | other |
| bgfx | `885f53c93889` | BSD-2-Clause |
| DiligentEngine | `46f44a362cd6` | Apache-2.0 |
| The-Forge | `cd5046893fab` | Apache-2.0 |

## Open

Study Godot's import pipeline and undo system before designing import settings and prefabs.
