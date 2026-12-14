# Known issues

- Nothing has run on a console: cache coherence, PAL, pad removal and loading from USB are unverified.
- PS2 audio has no volume or pan, and was checked in SPU2 memory and registers, never by ear.
- USB and memory-card boot were only tried in PCSX2. A `host:` or unknown boot device keeps the
  launcher's IOP, where a resident `libsd` could still stop audio from starting.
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
- Point lights exist only in baked vertex colours: they do not reach moving or `Lit` meshes,
  and baking has no shadows or occlusion.
- 3D collision: static colliders are triangles (at most 16384 per scene), moving colliders are
  axis-aligned boxes, the first-person body is two spheres, and nothing pushes it when a mover
  closes on it beyond that sphere push-out.
- glTF import merges every triangle mesh of the file into one mesh with one base-colour
  texture. No skins, animation, morph targets or other material maps; files may not reference
  anything outside their own folder.
- No 3D prefabs: a 3D level is built entity by entity, and the Scene view cannot place
  entities by clicking on geometry.
- Cooking runs on the UI thread; large imports will stall the editor.
- PNG, BMP and JPEG import have no automated test.
- Emulator tooling is Windows-only.
- A shared default PCSX2 install silently shares port 21512 between instances
  (see `docs/EMULATOR_INSTANCES.md`).
