# Project, scene and PAK files

Start with an editor-created project. Keep a copy before editing its JSON by hand.

## 1. Find the source files

| File | What to look for |
|---|---|
| `project.p2proj` | Project JSON. The editor writes `format`, `version`, `name`, `startupScene`, `budget`, `features` and a game `id` when present. |
| `scenes/*.p2scene` | Scene JSON. It holds the scene name, clear colour, optional music, fade, navigation and environment settings, plus entity records. |
| `assets/` | Imported source art and audio. Keep the imported files with the project. |
| `scripts/` | Native C behaviours compiled for desktop Play and linked into the PS2 ELF. |
| `prefabs/`, `data/` | Optional authored prefab and game data files. |

## 2. Inspect an entity

Open a scene file and look in the `entities` array. A record names an entity and gives it an
`id`. It can also record a parent, tag and disabled flag. The component data stores local
transforms, renderers, cameras and the gameplay features present on that entity. Stable
entity IDs identify authored objects. Cooked indices used by the runtime are scene-local.

## 3. Inspect the export as a package

The cooker collects scene data and associated assets into `GAME.PAK`. Scenes have sections
for entities, cameras, renderers, tiles and draw order, collision and navigation, scripts and
tags, animation, and optional data such as sectors and vehicle track points. Texture, mesh,
sound and game data entries are loaded as the game needs them. The entry directory and scene
groups allow a scene transition to change what is resident.

## Common mistakes

Save and reopen the project after edits outside the editor. Keep identifiers stable and preserve
source assets in version control. Rebuild the PAK from source instead of patching exported bytes.

## Next

[Cooker commands](cooker-reference.html) and [binary interface contracts](../../docs/INTERFACE_CONTRACTS.md).
