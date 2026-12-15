# Genre support

The target slice for each genre is in section 12 of the
[specification](../MERCURY_ENGINE_MASTER_PROMPT.md). A genre counts when its slice plays on the
PS2 build; a name in the editor does not. Nothing is hardware-tested.

| Template | State | What exists today |
|---|---|---|
| 2D platformer / metroidvania | Partial | Platformer sample: tile collision, one-way platforms, hazards, level changes. No abilities or persistent rooms |
| 3D platformer | Planned | First-person movement with jump and slopes; no third-person camera, platforms do not carry the player |
| FPS | Planned | First-person controller, switches, doors. No weapons, bots or deathmatch |
| Horror | Planned | Interaction, switches, doors, baked lighting. No positional sound or enemies |
| RPG / JRPG | Planned | Scripted sample with variables and memory card saves. No dialogue, inventory or combat systems |
| Racing, network co-op RPG, action RPG, fighting, strategy, sports, simulation, puzzle / rhythm, sandbox | Planned | Nothing specific |

Build order: RPG, FPS and racing slices come first; the others reuse what they prove.
