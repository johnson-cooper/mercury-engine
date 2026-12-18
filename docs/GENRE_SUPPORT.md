# Genre support

The target slice for each genre is in section 12 of the
[specification](../MERCURY_ENGINE_MASTER_PROMPT.md). A genre counts when its slice plays on the
PS2 build; a name in the editor does not. Nothing is hardware-tested.

| Template | State | What exists today |
|---|---|---|
| 2D platformer / metroidvania | Partial | Platformer sample: tile collision, one-way platforms, hazards, level changes. No abilities or persistent rooms |
| 3D platformer | Planned | First-person movement with jump and slopes; skinned characters and animation exist; no third-person camera, platforms do not carry the player |
| FPS | Slice, PCSX2 | Arena: two weapons, three bots, score, deathmatch; two to four players over a network with prediction and lag-compensated rifle shots (R-072), with a server match lifecycle, lobby and map rotation (R-076). Never played by a person or on a console |
| Horror | Planned | Interaction, switches, doors, baked lighting, navigation and a scripted enemy exist; no template |
| RPG / JRPG | Slice, PCSX2 | *The Quiet Bell*: dialogue, inventory, quests, real-time and turn-based combat, memory card saves; two-player co-op over a network (R-073). Never played by a person or on a console |
| Racing | Slice, PCSX2 | *Sunspur Circuit*: three laps against computer drivers, countdown, lap times, saved best lap (R-070). Network racing for one to four people and computer cars, predicted and reconciled, PCSX2 and scripted clients only (R-079) |
| Action RPG, fighting, strategy, sports, simulation, puzzle / rhythm, sandbox | Planned | Nothing specific |

"Slice, PCSX2" means the slice plays from start to finish in PCSX2 under scripted input and the
build is checked there; none has run on a console.

Build order: RPG, FPS and racing slices come first; the others reuse what they prove.
