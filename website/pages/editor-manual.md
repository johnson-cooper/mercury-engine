# Editor manual

Open a template project as described in [Get started](getting-started.html). Use this page
to find the command or panel that owns a particular edit.

## 1. Open and manage projects

In **Projects**, pick a template, give it a name and choose an empty directory before
pressing **Create**. **Open project file...** opens an existing `project.p2proj`. **File > Close
project** returns to Projects. **File > Save** saves your edits and **Quit** closes the editor.

| Menu | Use it to |
|---|---|
| File | Save, import assets, edit items, quests and dialogue in **Game data**, or enable modules in **Project features**. |
| Edit | Undo and redo edits or duplicate and delete the selection. |
| Scene | Add entities, create or open a scene, or make the current scene the startup scene. |
| Play | Start a network playtest, choose the bind interface, stop a session or open the playtest and replication panels. |
| Build | Build and run in PCSX2, cancel a build, export a folder, ISO or PAK, choose PCSX2 and open tool setup. |
| View | Restore panels, select a theme or choose, save and delete a layout. |
| Extensions | Run an installed extension command, cancel its process or manage extensions. |
| Help | Open the manual, keyboard shortcuts, setup, log folder, issue tracker or version information. |

## 2. Make and inspect a scene

1. Open **Hierarchy** and use **Add**. An entity appears with components for the selected
   kind. Right-click to add children, duplicate, delete, save a prefab or make a pool.
2. Use **Inspector** to set components and resource references. Click empty space in the
   Hierarchy to edit scene properties such as light, fog and music. Model inspection shows
   authored materials and cooked texture use. Animation clips can be previewed and scrubbed.
3. Use **Assets** to import a resource. Right-click an image to choose a texture format.
   Assign resources with the relevant component's picker in the Inspector.
4. Use the [Scene view controls](scene-view.html) to position objects or paint tiles.

## 3. Play, build and inspect output

1. Press **Play** for desktop testing. The **Game** tab shows the running scene. Esc stops Play.
2. Press **F5** for a PS2 build when PS2Build and PCSX2 are configured. Watch **Console**
   for cooker, compiler and process output. **Help > Set up tools...** opens the setup assistant.
3. Open **PS2 Budget** to see calculated cost, measured runtime data when available and project
   targets. Use **Warnings > Show** to go to the relevant entity or asset.
4. Open the **Network playtest** panel to see local server output and seat count. Open
   **Network replication inspector** from **Play** to see what the selected game profile sends
   and its estimated packet sizes. See the [network walkthrough](host-game.html).
5. Use **Export...** for a playable PS2 folder, ISO or dedicated-server package. **Build > Export
   cooked data (GAME.PAK)** exports only the data package.

## 4. Arrange panels and configure extensions

Drag dock tabs to reorganize the workspace, then use **View > Layout > Save layout as...**
to keep your arrangement. Use a preset to restore a known layout. **View > Theme** changes
the editor appearance. Extension installation and commands are covered in [Extensions](extensions.html).

## 5. Panel reference

| Panel | Holds | Notes |
|---|---|---|
| Projects | Template list, name, folder, **Create**, **Open project file...** | Shown with no project open |
| Hierarchy | Scene tree; **Add**; right-click for child, duplicate, delete, save prefab, make a pool | Click empty space to edit scene settings |
| Viewport | **Scene** (edit) and **Game** (play) tabs; **2D**; **Frame** | Right-drag turns or pans, wheel zooms |
| Inspector | Components of the selection; with nothing selected, scene settings | Ctrl-click a drag number to type it |
| Assets | Imported textures, models, sounds, fonts; drag in or **Import...** | Right-click a texture for its format |
| Console | Imports, cooker and compiler output, script errors | Read first when Play does nothing |
| PS2 Budget | Warnings, Memory, GS, Audio, Scenes, Profiler, Targets | See [Check your PS2 budgets](check-budgets.html) |
| Network playtest | Lobby state, seats, tick time, server output, **Stop** | Needs the Network feature |
| Network replication inspector | Snapshot contents and byte cost per client count | **Play** menu |
| Game data window | Items, quests, dialogues | **File > Game data...** |
| Setup assistant | Whether PS2Build and tools are present | **Help > Set up tools...** |

## 6. Menu reference

| Menu | Items |
|---|---|
| File | Save; import asset; Game data...; Project features; Close project; Quit |
| Edit | Undo, Redo, Select all (Ctrl+A), Duplicate, Delete |
| Scene | Add entities; new or open scene; make the current scene the startup scene |
| Play | Play with 2 clients; bind interface; stop; Network playtest and replication panels |
| Build | Build and Run (F5); cancel build; Export game folder, ISO image, cooked data (GAME.PAK), dedicated server folder; choose PCSX2; tool setup |
| View | Restore panels; Theme (Graphite, Midnight, Light, High contrast); Layout (Default, Outliner right, Large viewport, Profiling, save and delete your own) |
| Extensions | Run a command; cancel; manage ([Extensions](extensions.html)) |
| Help | Manual; keyboard shortcuts; setup; open the log folder; issue tracker; version |

## 7. Project features

**File > Project features** enables modules. Those named in the documentation: **Network**, **Particles**, **Vehicles**, **World sectors**
(needs 3D) and skinning for skeletal models. A script or data that refers to an optional module needs it enabled in the target build.

## 8. Settings found in scenes

Click empty space in the Hierarchy: **Music** and **Fade**, light, fog, **Sky** and **Tint**, **Navigation grid**, **Laps** (races), **Resident sectors**.

## 9. Shortcuts

| Keys | Action |
|---|---|
| Ctrl+S | Save |
| F5 | Build and Run |
| Esc | Stop Play |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+A | Select all visible entities |
| Ctrl+Click, Shift+Click | Multi-select (toggle or range) in Hierarchy, Viewport, Assets, Scenes |
| Ctrl+D, Del | Duplicate, delete selected entities |
| W, E, R | 3D: move, rotate, scale |
| V, B, E, R | 2D: select, paint, erase, fill rectangle |
| Right drag, wheel | Turn or pan, zoom |

## 10. Safety nets

Autosave every 30 seconds beside each scene and before Play; the editor offers it after a crash. **Help > Open the log folder** holds
`editor.previous.log`. Settings can be isolated per run for tests.

## More guides

[Scene and prefab authoring](scene-prefab-authoring.html), [collision and navigation](collision-navigation.html), [UI and fonts](ui-and-fonts.html),
[input and pads](input-and-pads.html), [cameras](cameras.html), [particles](particles-effects.html).

## Common mistakes

Check the startup scene before building, exporting or launching a network playtest. A scene can
be open for editing while the project boots into a different scene.

## Next

[Scene view controls](scene-view.html) and [editor shortcuts](editor-tour.html#shortcuts).

## Verification

The panel and menu lists were written from the installed editor documentation, `editor/app` sources and startup captures; no full interactive menu pass was run.
