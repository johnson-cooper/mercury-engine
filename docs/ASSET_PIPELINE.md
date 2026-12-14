# Asset pipeline

`project.p2proj` + `scenes/*.p2scene` + `assets/*` (each with a `.meta` holding its ID)
-> `cook()` -> `GAME.PAK` (format: `runtime/common/include/p2e/format.h`).

| Source | Cooked today |
|---|---|
| PNG, BMP, TGA, JPEG | PSMCT32, power of two 8..512 (box resize, with a warning), GS alpha |
| OBJ (`v`, `vt`, `vn`, `f`) | Non-indexed triangle list: position, UV and normal float4 streams. Materials ignored |
| glTF 2.0 and GLB | Every triangle primitive merged, node transforms applied; vertex colours and base-colour factor become RGBA8; one base-colour texture extracted as `<name>_color`; external buffers copied with the model |
| WAV (PCM 8/16, mono or stereo, 4000..48000 Hz) | Mono SPU2 ADPCM; a looping copy for scene music |
| Scene | Entities ordered parents first, per-component sections, 2D items in one list sorted by layer |
| Tilemap component | Cells and per-tile collision flags |
| Mesh batches | Triangles sorted along a Morton curve so each VU1 batch is compact, with one bounding sphere per batch |
| `Baked` mesh instance | Its own copy of the mesh: triangles split to 2 m, ambient, sun and point lights written to vertex colours, optional planar tiling UVs |
| Static `Collider` | World-space triangles in a uniform grid over X and Z (one collision asset per scene) |
| Moving `Collider` | A box that follows its entity |

The cooker follows level-exit triggers and packs every scene they lead to.

Properties: output is deterministic; only referenced assets are packed; missing references and
hierarchy cycles fail the cook; a scene over the GS texture, SPU2 sample or PAK
limit previews in the editor but cannot be exported.

Command line: `p2cook new <folder> <name> [platformer|firstperson]`, `p2cook cook <project.p2proj> <GAME.PAK>`.

## Not implemented

Palettised and 16-bit textures, swizzling, mipmaps, atlases, vertex quantisation,
skins and animation, LODs, streamed audio, content hashing and incremental cooking on disk,
duplicate detection, thumbnails, import settings.

Next steps in order of expected value: 8/4-bit palettised textures (4x-8x GS memory saving),
per-asset import settings.
