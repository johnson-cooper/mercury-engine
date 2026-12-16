# Asset pipeline

`project.p2proj` + `scenes/*.p2scene` + `assets/*` (each with a `.meta` holding its ID)
-> `cook()` -> `GAME.PAK` (format: `runtime/common/include/p2e/format.h`).

| Source | Cooked today |
|---|---|
| PNG, BMP, TGA, JPEG | PSMCT32, PSMT8 or PSMT4 (see below), power of two 8..512 (box resize, with a warning), GS alpha |
| OBJ (`v`, `vt`, `vn`, `f`) | Non-indexed triangle list: position, UV and normal float4 streams. Materials ignored |
| glTF 2.0 and GLB | Every triangle primitive merged, node transforms applied; vertex colours and base-colour factor become RGBA8; one base-colour texture extracted as `<name>_color`; external buffers copied with the model |
| WAV (PCM 8/16, mono or stereo, 4000..48000 Hz) | Mono SPU2 ADPCM; a looping copy for scene music and for sounds with **Loops** on |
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

## Sounds

A sound has one import setting, **Loops**, a checkbox in the Inspector for the sound selected in
the Assets panel (`"loops": true` in its `.meta`; absent means off). Scripts play such a sound with
[`p2e_loop_sound`](GAMEPLAY.md#loops); a Player or Trigger sound field given one draws a warning,
because it will not play.

- A loop stays in SPU2 memory and counts against its 1.5 MiB. It may be at most 256 KiB of ADPCM
  (about 40 s at 11 kHz, 20 s at 22 kHz); a larger one fails the cook and names the sound.
- Scene music ignores the setting. A sound used both as music and as a loop is packed once.
- ADPCM comes in blocks of 28 samples, and a shorter last block is filled with silence. For a
  repeat without a gap, make the length a multiple of 28 samples and let the end run into the
  start. The cooker encodes the first block of a **Loops** sound so that it decodes the same on
  every repeat.

## Skinned models

A glTF or GLB mesh with one skin also cooks its joints (at most 32) and its clips, sampled 30
times a second ([limits](GAMEPLAY.md#skeletal-animation)). What the scene adds to it:

- The **Skin** component's events are cooked with the entity: sorted by clip and time, each time a
  whole number of the runtime's ticks. A clip the mesh does not have or a time outside the clip
  fails the cook.
- A child's joint (`"socket": {"joint": "handR"}` in the scene file) is looked up by name in the
  parent's mesh. An unknown or ambiguous name fails the cook.
- With **Root motion** the culling sphere also covers the poses with the root held in place.

The scene file gains these keys only when they are used, so scenes that do not use them are saved
as before. They need PAK version 11: cook and build the runtime with the same engine version.

## Levels of detail

A mesh renderer may name up to two coarser meshes, each with the camera distance it takes over
at, and a distance beyond which nothing is drawn (`lods` and `cullDistance` in the scene file,
"Detail by distance" in the inspector). The coarser meshes are made by the artist: the cooker
does not simplify geometry. They use the same texture and material, and `Baked` instances get
baked copies of every level.

## Draw order and clusters

Mesh instances are sorted into clusters of at most 16 neighbours (median splits), so that the
runtime can reject or accept a whole cluster at once. Entities that can travel (movers,
keyframes, scripts, the player, and their children) are clustered apart from static ones.
Within a cluster, instances are ordered by material, texture and mesh.

## Layout of the PAK

1. The resident part: every scene, assets used by more than one scene, and effects and short
   music, which live in SPU2 memory.
2. One 2048-byte aligned group per scene: the meshes, textures, tilemaps and collision only
   that scene uses.
3. Looping sounds over 256 KiB of ADPCM, which are streamed rather than loaded.

The resident part and the largest group must fit 9 MiB; the file may be up to 256 MiB.

Properties: output is deterministic; only referenced assets are packed; missing references and
hierarchy cycles fail the cook; a project over the GS texture, SPU2 sample or loaded-data
limit previews in the editor but cannot be exported.

Command line:

```text
p2cook new <folder> <name> [platformer|firstperson|benchmark|gameplay]
p2cook cook <project.p2proj> <GAME.PAK> [scene]
p2cook budget <project.p2proj> [scene]      exit code 1 if something cannot fit
```

## Not implemented

16-bit textures, swizzling, mipmaps, atlases, vertex quantisation,
morph targets, automatic LOD generation, content hashing and incremental cooking on disk,
duplicate detection, thumbnails, import settings other than the texture format and **Loops**.
