# Known issues

- Nothing has run on a console: cache coherence, PAL, pad removal and loading from USB are unverified.
- The PS2 runtime keeps every texture resident (no streaming or palettes) and loads one PAK of at most 9 MiB.
- Build and Run from a restarted editor does not close an emulator left by the previous session,
  so two copies would share the ports. `pcsx2-instance.mjs stop` closes both.
- No automated desktop/PS2 image comparison.
- Editor verified on Windows with MSVC only.
- The editor finds `runtime/` in its source tree; it cannot be relocated yet.
- Gizmo edits of rotated children under non-uniform parent scale are approximate (shear).
- Dragging sprites in the viewport works for root entities only; rotation/scale use the inspector.
- Cooking runs on the UI thread; large imports will stall the editor.
- PNG, BMP and JPEG import have no automated test.
- Emulator tooling is Windows-only.
- A shared default PCSX2 install silently shares port 21512 between instances
  (see `docs/EMULATOR_INSTANCES.md`).
