# Editor architecture

| File | Responsibility |
|---|---|
| `editor/app/document.*` | Open project and scene, hierarchy operations, undo/redo, autosave. No UI |
| `editor/app/editor.*` | Panels, menus, project manager, preview lifecycle |
| `editor/app/build.*` | Cook, stage, PS2Build, launch PCSX2. Polled, never blocks |
| `editor/app/main.cpp` | SDL window, ImGui setup, event loop, automation flags |
| `editor/viewport/*` | GL backend of `P2eRenderer`, orbit camera, picking, gizmos |

- **Undo** stores whole-scene JSON snapshots (limit 200). Simple and always consistent;
  cost grows with scene size. Replace with commands if large scenes make it slow.
- **Play** runs `p2e_world_update` inside the editor process. There is no native gameplay
  code yet; isolate in a separate process before adding it.
- **Recook** happens when the document revision changes. A failed cook keeps the last good
  preview and logs the reason.
- **Settings** (recent projects, layout, PCSX2 path) live in the SDL preference folder, never
  in the project.
- **Automation:** `p2e_editor <proj> --screenshot out.png [--game] [--select name]`,
  `p2e_editor <proj> --build`.

## Build

```text
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug
```

`runtime/` is located from the source tree the editor was built in, or `P2E_ENGINE_ROOT`.
Packaging a relocatable editor is Milestone 9.

## Verified and not verified

Built and tested on Windows 11 with MSVC 19.44 only. macOS and Linux are intended targets
and have **not** been compiled.

## Missing against the specification

Prefabs, multi-select, 2D tile editor, material/animation/UI editors, asset thumbnails,
rename/move/delete of assets, drag assets into the viewport, project templates and settings,
light/camera visualisation, cancellable cooking on a worker thread.
