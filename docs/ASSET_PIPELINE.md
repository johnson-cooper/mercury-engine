# Asset pipeline

`project.p2proj` + `scenes/*.p2scene` + `assets/*` (each with a `.meta` holding its ID)
-> `cook()` -> `GAME.PAK` (format: `runtime/common/include/p2e/format.h`).

| Source | Cooked today |
|---|---|
| PNG, BMP, TGA, JPEG | PSMCT32, power of two 8..512 (box resize, with a warning), GS alpha |
| OBJ (`v`, `vt`, `vn`, `f`) | Non-indexed triangle list, three float4 streams, bounds. Materials ignored |
| Scene | Entities ordered parents first, per-component arrays, sprites sorted by layer |

Properties: output is deterministic; only referenced assets are packed; missing references and
hierarchy cycles fail the cook; a scene over the GS texture or PAK
limit previews in the editor but cannot be exported.

Command line: `p2cook new <folder> <name>`, `p2cook cook <project.p2proj> <GAME.PAK>`.

## Not implemented

glTF/GLB, palettised and 16-bit textures, swizzling, mipmaps, atlases, VU-friendly
partitioning and quantisation, LODs, audio, content hashing and incremental cooking on disk,
duplicate detection, thumbnails, import settings.

Next steps in order of expected value: 8/4-bit palettised textures (4x-8x GS memory saving),
glTF import, per-asset import settings.
