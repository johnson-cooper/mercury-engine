# Mercury glossary

Open a project and use these terms to navigate the editor and recognize its output files.

## 1. Identify project concepts

| Term | Meaning |
|---|---|
| Scene | A set of authored entities and scene-wide settings. |
| Entity | An object with optional components such as a renderer, collider or script. |
| Prefab | An editor-side reusable group of entities. |
| Pool | A pre-authored collection of entities that scripts can enable and disable. |
| Collider | Geometry used to block movement or answer collision queries. |
| Trigger | A gameplay volume that can react to a player. |
| Navigation grid | Cooked walkability information used by pathfinding. |
| HUD | On-screen display such as a score or health indicator. |
| Behaviours | C callbacks registered under names used by Script components. |

## 2. Recognize build and runtime terms

| Term | Meaning |
|---|---|
| Cooker | The tool that converts source data into runtime data. |
| ELF | The executable form of a PS2 game. |
| PAK | The package of cooked data loaded by the runtime. |
| EE | The PS2's main processor and its associated memory. |
| GS | The PS2's graphics hardware and its local memory. |
| IOP | The processor used for input/output and related services. |
| SPU2 | PS2 sound hardware and its sample memory. |
| Snapshot | A message describing server state for clients. |
| Replication | Keeping relevant game state synchronized from the server to clients. |

## Common mistakes

A stable authored entity ID can be meaningful across edits. A dense runtime index is local to
the cooked scene and is what most behaviours receive.

## Next

[Editor manual](editor-manual.html) and [file formats](project-formats.html).
