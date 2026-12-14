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
- **Play** runs `p2e_world_update` inside the editor process. There is no native gameplay
  code yet; isolate in a separate process before adding it.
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

## Verified and not verified

Built and tested on Windows 11 with MSVC 19.44 only. macOS and Linux are intended targets
and have **not** been compiled.

## Missing against the specification

Multi-select, material/animation/UI editors, asset thumbnails, rename/move/delete of assets,
drag assets into the viewport, project templates and settings, cancellable cooking on a
worker thread. A plugin or extension API is planned in Milestone 10.
