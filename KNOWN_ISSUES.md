# Known issues

- The PS2 runtime does not yet read GAME.PAK (T-003).
- Editor verified on Windows with MSVC only.
- The editor finds `runtime/` in its source tree; it cannot be relocated yet.
- Gizmo edits of rotated children under non-uniform parent scale are approximate (shear).
- Dragging sprites in the viewport works for root entities only; rotation/scale use the inspector.
- Cooking runs on the UI thread; large imports will stall the editor.
- Image import (PNG and others) has no automated test.
- Emulator tooling is Windows-only.
- A shared default PCSX2 install silently shares port 21512 between instances
  (see `docs/EMULATOR_INSTANCES.md`).
