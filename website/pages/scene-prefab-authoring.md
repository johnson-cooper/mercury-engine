# Scene and prefab authoring

A **scene** is a set of entities with components, plus scene-wide settings. A **prefab** is a saved entity you can place
again. This page covers the authoring actions that exist in the editor.

## Scenes

| Action | How |
|---|---|
| New scene | **Scene** menu, create a scene. A project may hold several; scripts switch with `p2e_load_scene`. |
| Open a scene | **Scene** menu. The one open for editing may differ from the one the game starts in. |
| Startup scene | **Scene** menu, make the current scene the startup scene. Builds, exports and playtests start there. |
| Scene settings | Click empty space in the **Hierarchy**: music, **Fade**, light, fog, **Sky**, laps (races), navigation grid, **Resident sectors**. |
| Save | **Ctrl+S**. The editor also autosaves beside each scene every 30 seconds and before Play. |

Scenes are `scenes/*.p2scene` files. The cooker includes every scene the startup scene can reach through scene
references. A scene change destroys every script without calling `destroy`; game variables, items and quest stages
survive.

## Entities and components

1. **Add** in the **Hierarchy** creates an entity with the components of the chosen kind.
2. Right-click: add a child, duplicate (**Ctrl+D**), delete (**Del**), save as prefab, make a pool.
3. Add components in the **Inspector**. Common ones: Transform, MeshRenderer, SpriteRenderer, Tilemap, Collider,
   Trigger, Script, Text, Camera, Sound, Particle emitter, Vehicle, Sector, Skin.
4. A child follows its parent. Do not parent a vehicle or an entity moved with `p2e_path_follow` to something that moves.

## Pools

An entity cannot be created at run time; a scene's entities are fixed when cooked. Give several disabled entities one tag,
or right-click an entity and choose **Make a pool of 8**. `p2e_spawn(w, p2e_hash("tag"))` enables one and
`p2e_despawn` returns it.

## Prefabs

1. Right-click an entity and choose **Save as prefab**. A file is written under `prefabs/`.
2. **Add > Prefab** places an instance. An instance is ordinary entities in the scene, so prefabs cost nothing at
   run time.
3. **Apply to the prefab and its instances** pushes your edit to the prefab file and to instances in the open scene.
4. **Reload instances from the prefab** re-reads the file. An instance keeps its name, placement, enabled state and
   script settings.
5. Only instances in the open scene are updated. Writing the prefab file is not undone by Undo.

## Limits

| What | Limit |
|---|---|
| Scripted entities per scene | 256, one behaviour each |
| Keyframe animations, keys per scene | 128 and 2048 |
| Skinned entities | 16 |
| Particle emitters | 16 |
| Sectors | 16 |
| Vehicles | 8 |

Past a limit the cook fails and names the cause. The scene's state must also fit in 256 KiB.

## Check your work

Run **PS2 Budget** and `p2cook budget project.p2proj scenes/<name>.p2scene` for one scene.

## Verification

Written from the editor manual, the gameplay guide's prefab and pool text and the limits table. Not rerun in the
editor for this page. Prefab files were not exercised here.

## Next

[Collision and navigation authoring](collision-navigation.html), [Editor manual](editor-manual.html).
