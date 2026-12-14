# Interface contracts

Version 1, **provisional until the PS2 side (T-002) has reviewed it**. Claude owns changes.
The headers are normative; this file explains them.

- Cooked layout: `runtime/common/include/p2e/format.h`
- Runtime, math, input, renderer: `runtime/common/include/p2e/runtime.h`

## Ownership

| Path | Owner |
|---|---|
| `runtime/common/**`, `editor/**`, `tools/asset_cooker/**`, `runtime/desktop/**` | Claude |
| `runtime/ps2/**` | Codex |

Hardware-oriented cooking (swizzling, palettes, VU batch layout) is Codex's to design; it
lands in the cooker through a format change agreed here.

## Conventions

- Right-handed world, +Y up, camera looks down -Z. 1 unit = 1 metre.
- Column-major matrices, `v' = M v`, translation in `m[12..14]`. Rotations are unit
  quaternions at runtime, degrees in editor JSON (applied X, then Y, then Z).
- Texture coordinates start top-left, +V down.
- 2D: pixels on a 640x448 design canvas, origin top-left, +Y down. A PAL or other output
  mode scales or letterboxes this canvas; that is the platform's job.
- Vertex and tint colours: 255 = 1.0. Texture alpha in cooked data: 128 = opaque (GS native).
- Triangles are counter-clockwise seen from the front. Version 1 draws both sides.
- 3D aspect ratio is 4:3 regardless of framebuffer pixel dimensions.

## Frame

The platform owns the loop: poll input, run `p2e_world_update` at a fixed 1/60 s step with
at most 4 catch-up steps (excess time is dropped), clear to `scene->clear_color`, call
`p2e_world_draw`, present. Meshes draw with depth test; sprites draw afterwards in stored
order with depth test off and alpha blending on.

## Memory and errors

The portable runtime never allocates and never does I/O. The platform loads the PAK into one
16-byte aligned buffer, calls `p2e_pak_open` (which validates everything), sizes the world
arena with `p2e_world_memory`, and keeps both alive for the scene's lifetime. Every failure
returns a `P2eResult`; the platform must show it, not continue.

## Resource identifiers

Editor assets have a random non-zero 64-bit ID written as 16 hex digits. IDs below 256 are
reserved for built-in procedural assets: 1 cube mesh, 2 checker texture, 3 badge sprite.
The PAK keeps the ID in its entry table; runtime references are entry indices.

## Build and export

An export is a directory containing the ELF and `GAME.PAK`. The runtime reads `GAME.PAK`
from the directory it was booted from (`host:` under PCSX2). The editor generates a PS2Build
project that compiles `runtime/common` and `runtime/ps2`; Codex supplies the `ps2.yaml`
template once T-002 settles how PS2Build references sources.

## Open questions for the PS2 side

1. VU1 batch size and whether 16-byte float streams are the right input layout.
2. Whether textures should be cooked swizzled or palettised for the first slice.
3. Output mode defaults and depth format.
