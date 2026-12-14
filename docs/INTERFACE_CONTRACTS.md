# Interface contracts

Version 2 (2D gameplay, audio, several scenes). Claude owns changes.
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
- Textures are sampled bilinear with repeat.
- Triangles are counter-clockwise seen from the front. Version 1 draws both sides.
- 3D aspect ratio is 4:3 regardless of framebuffer pixel dimensions.

## Frame

The platform owns the loop, in this order:

1. Poll input.
2. `p2e_world_update` at a fixed 1/60 s step, at most 4 catch-up steps (excess time is
   dropped).
3. Start the sounds in `world->sounds[0..sound_count)`, then set `sound_count` to 0.
4. If `world->next_scene != P2E_NONE`, load that entry with `p2e_world_init` (it may equal
   the current one: a restart). Do this after step 3, which holds the exit's own sound.
5. Clear to `scene->clear_color`, call `p2e_world_draw`, present.

Meshes draw first, with depth test, through the first visible camera. The 2D items follow
back to front with depth test off and alpha blending on:

- `draw_quads`: 1 to 64 axis-aligned quads sharing a texture and tint, already clipped to
  the canvas. `u0 > u1` mirrors. This is the common path (tiles, sprites, text).
- `draw_sprite`: one rotated sprite. It may leave the canvas, so the backend clips it.

A sound entry is SPU2 ADPCM (`P2eSoundHeader`, mono). `scene->music` is a looping entry or
`P2E_NONE`; keep it playing across a scene change that names the same entry. All sounds of
a PAK fit in `P2E_SPU_SAMPLE_BYTES` together, so a backend may upload them all at start.

The PS2 audio backend is behind `runtime/ps2/ee/audio.h`: `audio_init`, `audio_scene`,
`audio_update`.

## Memory and errors

The portable runtime never allocates and never does I/O. The platform loads the PAK into one
16-byte aligned buffer, calls `p2e_pak_open` (which validates everything), sizes the world
arena with `p2e_pak_world_memory` (the largest scene), and keeps both alive while running.
Every failure returns a `P2eResult`; the platform must show it, not continue.

Capacities are the `P2E_MAX_*` values in `format.h`. Running out of sound events in one
frame drops the extra sounds; nothing else is dropped silently.

## 2D gameplay (shared, not per platform)

Tile collision (solid, one-way platform, hazard), the player controller, moving objects,
collect/hazard/goal triggers, the camera, sprite animation and text layout live in
`runtime/common/src/world.c`. Backends only draw, play sound and read the pad, so the
console and the editor preview behave the same.

## Resource identifiers

Editor assets have a random non-zero 64-bit ID written as 16 hex digits. IDs below 256 are
reserved for built-in procedural assets: 1 cube mesh, 2 checker texture, 3 badge sprite,
4 font (8x8 cells, ASCII 32 to 95, 16 per row).
The PAK keeps the ID in its entry table; runtime references are entry indices.

## Build and export

An export is a directory containing the ELF and `GAME.PAK`. The runtime reads `GAME.PAK`
from the directory it was booted from (`host:` under PCSX2). The editor generates a PS2Build
project that compiles `runtime/common` and `runtime/ps2`; Codex supplies the `ps2.yaml`
template once T-002 settles how PS2Build references sources.

## PS2 targets agreed with T-002 (pending hardware validation)

- VU1 input is three 16-byte float streams (48 bytes per vertex), at most 72 vertices per
  batch; normals are skipped for unlit drawing.
- Textures: linear, power of two, PSMCT32, at most 512x512, GS alpha. The backend pads
  sub-quadword transfers in staging.
- Output: interlaced field mode, 640x448, two CT32 buffers plus a PSMZ16S depth buffer,
  4:3 framing, PAL centred. That leaves 1296 KiB for textures, counted in whole 8 KiB pages
  (`P2E_CT32_TEXTURE_BYTES`).
- `GAME.PAK` is at most 9 MiB (`P2E_MAX_PAK_BYTES`). `CookResult::blockers` lists a broken
  limit: the desktop preview still draws, but export and `p2cook cook` refuse.
- PS2Build writes objects outside `-o` for sources reached through several `..`, so an
  export stages runtime sources beneath the build directory.
