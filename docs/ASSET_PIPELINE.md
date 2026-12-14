# Asset pipeline

`project.p2proj` + `scenes/*.p2scene` + `assets/*` (each with a `.meta` holding its ID)
-> `cook()` -> `GAME.PAK` (format: `runtime/common/include/p2e/format.h`).

| Source | Cooked today |
|---|---|
| PNG, BMP, TGA, JPEG | PSMCT32, PSMT8 or PSMT4 (see below), power of two 8..512 (box resize, with a warning), GS alpha |
| OBJ (`v`, `vt`, `vn`, `f`) | Non-indexed triangle list: position, UV and normal float4 streams. Materials ignored |
| glTF 2.0 and GLB | Every triangle primitive merged, node transforms applied; vertex colours and base-colour factor become RGBA8; one base-colour texture extracted as `<name>_color`; external buffers copied with the model |
| WAV (PCM 8/16, mono or stereo, 4000..48000 Hz) | Mono SPU2 ADPCM; a looping copy for scene music |
| Scene | Entities ordered parents first, per-component sections, 2D items in one list sorted by layer |
| Tilemap component | Cells and per-tile collision flags |
| Mesh batches | Triangles sorted along a Morton curve so each VU1 batch is compact, with one bounding sphere per batch |
| `Baked` mesh instance | Its own copy of the mesh: triangles split to 2 m, ambient, sun and point lights written to vertex colours, optional planar tiling UVs |
| Static `Collider` | World-space triangles in a uniform grid over X and Z (one collision asset per scene) |
| Moving `Collider` | A box that follows its entity |

## Texture formats

Each imported texture has a `format` in its `.meta` sidecar, set from the editor's asset list or
the GS tab of the budget window:

| Format | Cooked | Notes |
|---|---|---|
| `rgba32` (default) | 32 bits per texel | Full colour |
| `auto` | T4 up to 16 colours, T8 up to 256, else 32-bit | Never changes a pixel |
| `indexed8` | 8 bits per texel and a 256-entry palette | Median cut if there are more colours, with a warning |
| `indexed4` | 4 bits per texel and a 16-entry palette | The same, to 16 colours |

A texture takes whole 8 KiB GS pages, so indexing saves memory only when it needs fewer pages:
a 256x256 image goes from 256 KiB to 64 (T8) or 32 (T4). Built-in textures stay 32-bit.

The cooker follows level-exit triggers and packs every scene they lead to.

Properties: output is deterministic; only referenced assets are packed; missing references and
hierarchy cycles fail the cook; a scene over the GS texture, SPU2 sample or PAK
limit previews in the editor but cannot be exported.

Command line:

```text
p2cook new <folder> <name> [platformer|firstperson|benchmark|gameplay]
p2cook cook <project.p2proj> <GAME.PAK> [scene]
p2cook budget <project.p2proj> [scene]      exit code 1 if something cannot fit
```

## Not implemented

16-bit textures, swizzling, mipmaps, atlases, vertex quantisation,
skins and animation, LODs, streamed audio, content hashing and incremental cooking on disk,
duplicate detection, thumbnails, import settings other than the texture format.
