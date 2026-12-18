# p2cook command-line reference

Use the cooker from the Mercury tools when automating project creation, budget checks or export.
Start in a terminal where the appropriate `p2cook` executable is available. Put quotes around
paths or names that contain spaces. Angle brackets here name required arguments and square
brackets mark optional arguments.

## 1. Create or select a project

| Invocation | Expected result |
|---|---|
| `p2cook new <folder> <name> [template]` | Creates a project. Omit the template for a starter 3D scene. Template names are `platformer`, `firstperson`, `gameplay`, `arena`, `rpg`, `racing`, `benchmark`. |
| `p2cook racetrack <project.p2proj>` | Regenerates the racing project circuit from `data/track.txt`. Back up the project and close the scene before regenerating. |
| `p2cook cook <project.p2proj> <GAME.PAK> [scene]` | Writes the cooked package and prints its entries and total size. |
| `p2cook budget <project.p2proj> [scene]` | Prints analysis and warnings, including errors where the package would exceed a limit. |

If you omit the scene argument, the cook and budget commands start from the project's startup scene.
An explicit scene is a project-relative scene path such as `scenes/level2.p2scene` in the platformer.

## 2. Stage or export

| Invocation | Expected result |
|---|---|
| `p2cook ps2yaml <project.p2proj> <staged.yaml> <ps2.yaml>` | Writes a PS2Build manifest using the input template and project feature choices. |
| `p2cook export <project.p2proj> <folder-or-iso> --elf <game.elf>` | Cooks the project and exports it with your prebuilt ELF. A destination ending in `.iso` selects disc export. |
| `p2cook export-server <project.p2proj> <folder>` | Packages the startup game, the corresponding local server executable, a configuration file and a README. |

The prebuilt ELF must match the PAK version, enabled features and project scripts. Server export
requires a supported Arena, RPG or Racing project with the Network feature and corresponding
host binaries. Use [the project walkthrough](host-game.html) for a local playtest first.

## 3. Read the exit status

| Status | Meaning |
|---|---|
| 0 | Command completed. Read any warnings and advice. |
| 1 | A command failed, budget analysis found a blocking error, or loading/export threw an error. Read the printed message. |
| 2 | Arguments did not match a supported invocation. The command prints its usage. |

## Common mistakes

A PAK contains game data. Start the matching ELF to play it and export the pair together.

## Next

[Project, scene and PAK formats](project-formats.html) or [environment variables](tool-environment.html).
