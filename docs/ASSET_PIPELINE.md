# Asset pipeline

`project.p2proj` + `scenes/*.p2scene` + `assets/*` (each with a `.meta` holding its ID)
-> `cook()` -> `GAME.PAK` (format: `runtime/common/include/p2e/format.h`).

| Source | Cooked today |
|---|---|
| PNG, BMP, TGA, JPEG | PSMCT32, power of two 8..512 (box resize, with a warning), GS alpha |
| OBJ (`v`, `vt`, `vn`, `f`) | Non-indexed triangle list, three float4 streams, bounds. Materials ignored |
| WAV (PCM 8/16, mono or stereo, 4000..48000 Hz) | Mono SPU2 ADPCM; a looping copy for scene music |
| Scene | Entities ordered parents first, per-component sections, 2D items in one list sorted by layer |
| Tilemap component | Cells and per-tile collision flags |

The cooker follows level-exit triggers and packs every scene they lead to.

Properties: output is deterministic; only referenced assets are packed; missing references and
hierarchy cycles fail the cook; a scene over the GS texture, SPU2 sample or PAK
limit previews in the editor but cannot be exported.

Command line: `p2cook new <folder> <name> [platformer]`, `p2cook cook <project.p2proj> <GAME.PAK>`.

## Not implemented

glTF/GLB, palettised and 16-bit textures, swizzling, mipmaps, atlases, VU-friendly
partitioning and quantisation, LODs, streamed audio, content hashing and incremental cooking on disk,
duplicate detection, thumbnails, import settings.

Next steps in order of expected value: 8/4-bit palettised textures (4x-8x GS memory saving),
glTF import, per-asset import settings.
