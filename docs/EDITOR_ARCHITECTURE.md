# Editor architecture

| File | Responsibility |
|---|---|
| `editor/app/document.*` | Open project and scene, hierarchy operations, undo/redo, autosave. No UI |
| `editor/app/editor.*` | Panels, menus, project manager, preview lifecycle |
| `editor/app/chrome.cpp` | View menu, toolbar, status bar |
| `editor/app/theme.*` | Colour themes, metrics, interface font |
| `editor/app/layout.*` | Built-in and saved window layouts, interface settings |
| `editor/app/build.*` | Cook, stage, PS2Build, then launch PCSX2 or write a game folder or ISO. Polled, never blocks |
| `editor/app/main.cpp` | SDL window, ImGui setup, event loop, automation flags |
| `editor/viewport/*` | GL backend of `P2eRenderer`, orbit camera, picking, gizmos |

- **Undo** stores whole-scene JSON snapshots (limit 200). Simple and always consistent;
  cost grows with scene size. Replace with commands if large scenes make it slow.
- **Play** runs `p2e_world_update` inside the editor process, with the project's C scripts loaded
  as a library. A script that crashes or loops takes the editor with it.
- **Recook** happens when the document revision changes. A failed cook keeps the last good
  preview and logs the reason.
- **Settings** (recent projects, theme, panels, layouts, PCSX2 path) live in the SDL preference
  folder, never in the project.
- **Automation:** `mercury-engine <proj> --screenshot out.png [--game] [--select name]
  [--theme name] [--layout name]`, `mercury-engine <proj> --build`,
  `mercury-engine <proj> --export <folder or file.iso>`.

## Themes and layouts

View > Theme: Graphite (default, dark), Midnight, Light, High contrast. The font is Roboto
Medium from `fonts/` beside the program.

View > Layout (also at the right of the toolbar): Default, Outliner right, Large viewport,
Profiling, and layouts saved with "Save layout as...". Panels can be dragged to dock anywhere,
closed, and reopened from the View menu. The toolbar and status bar can be hidden. The status
bar shows the latest console line and the GS, SPU2 and PAK totals against their limits.

## Build

```text
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug
```

`runtime/` is `P2E_ENGINE_ROOT`, else the folder beside the program, else the source tree the
editor was built in.

## Tools outside the editor

`setup.cpp` finds PS2Build and the host C compiler and says what would install a missing one;
it installs nothing. `setup_ui.cpp` shows that, and runs the command only when asked.
`compiler.cpp` builds project scripts and C extensions with the bundled TinyCC (Apple's `cc` on
macOS); `editor/tinycc.cmake` builds TinyCC with the editor.

## Verified and not verified

Developed and tested on Windows 11 with MSVC 19.44. Linux and macOS are built and tested by
continuous integration ([CI.md](CI.md)); neither has had hands-on use on a desktop.

## Missing against the specification

Multi-select, material/animation/UI editors, asset thumbnails, rename/move/delete of assets,
drag assets into the viewport, project settings, and cancellable cooking on a worker thread.

## Model inspection

The Inspector reads source glTF material data through the cooker importer and shows texture
allocation from the cooked budget report. Animation frame counts come from the skin importer,
and the Scene view draws a temporary clip state through the existing CPU skinning path.

## Collision and navigation inspection

The Scene view reads the validated preview PAK for static triangles, moving boxes, tile flags
and links between navigation cells. The level check shares the cooker's static floor and
walker-clearance queries. The probe advances the runtime navigation search without stepping
scripts or gameplay.

## Network replication inspection

The inspector uses the export's project profile and reads cooked scene metadata for entity
counts. CMake derives field names and record sizes from the shared snapshot headers and codec
tables. The host tests compare the resulting sizes against bytes written by the real encoder.
The editor stays offline and reads live statistics through its bounded playtest process pipe.
