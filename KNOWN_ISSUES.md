# Known issues

- Nothing has run on a console: cache coherence, PAL, pad removal and loading from USB are unverified.
- PS2 audio has no volume or pan, and was checked in SPU2 memory and registers, never by ear.
- The PS2 runtime does not reset the IOP or load storage drivers, so booting from USB or a
  memory card may fail (`docs/HARDWARE_VALIDATION.md`). A loader that leaves its own `libsd`
  resident could stop audio from starting.
- The PS2 runtime keeps every texture of every scene resident (no streaming or palettes) and
  loads one PAK of at most 9 MiB.
- Build and Run from a restarted editor does not close an emulator left by the previous session,
  so two copies would share the ports. `pcsx2-instance.mjs stop` closes both.
- No automated desktop/PS2 image comparison, and no automated editor UI test.
- Editor verified on Windows with MSVC only.
- The editor finds `runtime/` in its source tree; it cannot be relocated yet.
- Gizmo edits of rotated children under non-uniform parent scale are approximate (shear).
- Tilemaps ignore the rotation and scale of their entity.
- Dragging a child of a rotated or scaled parent in the 2D view moves it in the parent's axes.
- The built-in font has ASCII 32 to 95 only (lower case draws as upper case); text is at most
  31 characters.
- Opening another scene clears the undo history.
- Cooking runs on the UI thread; large imports will stall the editor.
- PNG, BMP and JPEG import have no automated test.
- Emulator tooling is Windows-only.
- A shared default PCSX2 install silently shares port 21512 between instances
  (see `docs/EMULATOR_INSTANCES.md`).
