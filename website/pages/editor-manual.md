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

## Common mistakes

Check the startup scene before building, exporting or launching a network playtest. A scene can
be open for editing while the project boots into a different scene.

## Next

[Scene view controls](scene-view.html) and [editor shortcuts](editor-tour.html#shortcuts).
