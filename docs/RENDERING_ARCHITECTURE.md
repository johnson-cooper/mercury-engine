# PS2 rendering decisions

## Implemented in the probe

[main.c](../runtime/ps2/ee/main.c) initializes the GIF DMA channel and
PS2Build's PS2SDK-derived graph library. Two CT32 framebuffers alternate.
The draw library emits an environment, a full-screen GS sprite, a centered
sprite and FINISH. Normal GIF DMA synchronizes the source range. The loop
waits for channel completion, GS FINISH and then vertical blank before
changing both filtered display pointers. A readable Cross button changes
the rectangle color. Only idle input has been observed.

This synchronous PATH3 sequence provides a small correctness reference.
It deliberately serializes work. The proof has no depth surface, uploaded
textures, game loop, renderer callbacks or running microprogram.

## Next backend under the agreed v1 contract

[Interface contracts](INTERFACE_CONTRACTS.md) and
[format.h](../runtime/common/include/p2e/format.h) own the ABI. The following
is a design for the next backend. It has not been benchmarked.

- Use the existing C callback table once per camera, mesh or sprite.
  Avoid indirect calls per vertex. Keep 64-bit asset IDs in the table and
  resolve 32-bit entry indices on the hot path. Keep float transforms on EE
  initially. Measure matrix rebuilds and per-axis sin, cos and normalization
  before introducing dirty propagation or a VU0 math path.
- Load one little-endian `P2PK` with a 16-byte aligned base, entry table
  and blobs. Use `p2e_pak_open` before any access. The `P2SC` scene has
  parent-first entities and offset/count arrays. Preserve mesh and sorted
  sprite order. Use at most 1,024 assets, 2,048 entities and 2,048 entries
  per component array. These are format ceilings. Apply [memory limits](MEMORY_BUDGETS.md)
  independently. Latch backend failures in the callback context, stop
  emission and surface the error at frame end.
- Right-handed metres, +Y up, camera facing −Z, column-major matrices,
  `clip = P * V * M * position`. Use the first visible invertible camera,
  vertical FOV in radians and a 4:3 display aspect. CCW is front facing,
  v1 draws both sides. Keep coordinates floating point until clipped.
  Convert to GS 12.4 XY after viewport offset, and use larger integer Z
  for nearer depths with a matching clear and comparison. Test near/far
  precision and coplanar surfaces on console.
- Region-select interlaced field mode. Center the 640×448 canvas for PAL.
  Double CT32 plus **PSMZ16S** leaves 1,296 KiB before texture overhead.
  [gsKit initialization](https://github.com/ps2dev/gsKit/blob/19e43bcfb40a1ab76feab170385334122e0fe648/ee/gs/src/gsInit.c#L380-L383)
  switches plain Z16 to Z16S for CT32. This is compatibility evidence,
  pending console verification. Z32 improves precision but reduces free
  space to 736 KiB. CT16 saves memory at a visible color cost.

### VU1 input, scratch and submission

The `P2MS` mesh has at most 65,535 expanded triangle-list vertices. Separate
float4 streams hold position (xyz1), UV (uv10) and normal (xyz0), **48 bytes
total per vertex**. One V4_32 UNPACK per active stream can consume aligned
PAK data directly. Skip the normals for unlit rendering. Use the cooked
batch count, a positive multiple of three no greater than 72, and shorten
the last batch to the remaining vertices. Empty meshes emit no work.

Proposed VU1 data map in 16-byte quadwords

| Range | Use | Size |
|---|---|---:|
| 0–63 | Shared constants stable across both slots | 64 |
| 64–543 | Slot A | 480 |
| 544–1023 | Slot B | 480 |

Per slot reserve 72 each for positions, UVs and normals at offsets 0,
72 and 144. Reserve 47 for per-draw matrices, tint, counts and scratch at
216, one GIF tag at 263 and 216 output quadwords at 264 for PACKED ST,
RGBAQ and XYZ2. Total `3×72 + 47 + 1 + 3×72 = 480`. The last output ends
exactly at the slot boundary. Never speculate a read or write into the
next slot. This allocation has no worst-case triangle expansion space.

1. Upload a checked ≤2,048 instruction-pair program with VIF1 MPG.
   Configure BASE 64 and OFFSET 480, use TOP-relative UNPACK and XTOP.
   Keep shared constants immutable until both slots drain. Guard every
   packet reservation before writing and split before capacity is reached.
2. Build cache-line isolated DMA chains with aligned REF data. Keep all
   referenced ranges alive and coherent through consumption. Start with
   MSCAL. Wait for the relevant VU and GIF work before reusing a slot,
   changing global state or overwriting texture storage. DMA idle alone
   cannot prove XGKICK or rasterization is complete.
3. Transform, classify, compute Q = 1/w and ST = UV × Q, emit packed
   output and XGKICK. Respect division latency, CLIP flag delays and branch
   delay slots. Test the EE reference against the microprogram using
   identical inputs. Route uncertain bounds or crossing triangles to a
   bounded homogeneous clipping fallback. Reject only fully outside
   geometry. Do not drop a triangle just because one vertex crosses near.
4. Start with one ordered material stream and measure before overlapping
   PATH3 uploads with PATH1 draws. Record channel wait, VU wait, FINISH
   wait, submitted and clipped triangles, bytes uploaded and state changes.
   Quantized streams and strips need separate accuracy and timing trials.

### Textures and UI

`P2TX` v1 contains top-down linear CT32, power-of-two dimensions through
512, GS alpha 0–128. A normal GS host-to-local image transfer handles the
destination layout. Do not preswizzle this stream. Respect TBW and
TEX0 dimensions independently. Zero-pad partial quadwords in staging
without reading past the pixel payload. Synchronize texture uploads and
flush the GS texture cache before sampling. Pin the working set through
its last draw. Track upload and eviction counts by asset. Add CT16 and
indexed T8/T4 only with a versioned CLUT format and preview tests.

Use bilinear repeat. Convert white tint 255 to GS modulation unity 128
and map tint opacity consistently with native texture alpha. Draw sprites
after depth-tested geometry with depth writes masked, always-pass Z and
alpha blending. Use GS sprites for axis-aligned quads and triangles for
rotation. Screen origin is top left, +Y and +V down. GS fixed UV uses
10.4 texel coordinates. Use STQ or split when fixed UV would overflow.

### Why this path

SDK graph/draw/dma keeps the probe small and leaves PATH1 under explicit
backend control. gsKit is a useful queue and texture-management reference,
but combining independent GS allocators would risk overlap. ps2gl adds
state translation and LGPL review. Tyra and tyraX show useful batching and
residency patterns, with larger C++ and build dependencies. See the
[source and license audit](research/ps2-references.md). No third-party
engine or port code was imported.
