# PS2 rendering and frame loop

[Interface contracts](INTERFACE_CONTRACTS.md) and
[format.h](../runtime/common/include/p2e/format.h) own the ABI.
[Build instructions](BUILD_SYSTEM.md) cover both the VU1 default and the
`P2E_EE_ONLY` reference configuration. See [validation](HARDWARE_VALIDATION.md)
for PCSX2 observations and [memory budgets](MEMORY_BUDGETS.md) for limits.

## Boot and frame ownership

[loader.c](../runtime/ps2/ee/loader.c) reads the header of the sibling `GAME.PAK`,
then its resident part, into a 64-byte aligned 9 MiB buffer, and `p2e_pak_open`
validates it. Before each scene, [main.c](../runtime/ps2/ee/main.c) has the loader
read that scene's group behind the resident part (nothing is read for the same
scene again), `p2e_world_init` populates a separate 512 KiB arena, and
`renderer_scene` checks the arrived meshes and replaces the textures in GS
memory with the ones this scene draws with. Pointers to resident assets last for
the life of the game; pointers into a group last until the next scene. There is
one world and one renderer. Startup loads ROM SIO2MAN and PADMAN for port 1.

Each present samples the pad once. Digital bits become active-high and the
four analog axes use a 12-count dead zone around 128. An unstable or absent
pad gives neutral input. The code requests analog mode if needed. The shared
update drives the player, triggers and scene changes from `P2eInput`; a scene
change reuses the arena and the group part of the PAK buffer.

A 64-bit SDK bus timer advances the simulation by integer steps of
`kBUSCLK / 60` ticks. Up to four `p2e_world_update` calls receive 1/60 s
each. Excess whole steps increment `dropped` and the fractional remainder
carries forward. Rendering happens even on a zero-update frame. Heartbeats
sample every 60 presents. `frame_us` includes pad polling through VSync
and excludes the subsequent log call.

[renderer.c](../runtime/ps2/ee/renderer.c) clears the back buffer to scene RGB
and depth zero, then passes a `P2eRenderer` table to `p2e_world_draw`. The
first visible invertible camera selects the view. Meshes are drawn first, then
the 2D items in cooked draw order. The first mesh of a frame waits for the GIF
DMA channel and opens a VIF1 chain; the first 2D item, or the end of the frame,
closes it and waits for VIF1, VU1 and every GIF path. The renderer latches
errors and stops packet emission. After GS FINISH and vertical blank it
switches the filtered display to the completed buffer. A returned failure
prints the reason and transfers control to the SDK debug screen until restart.
SDK calls that hang or a failed GS may prevent this terminal path from
displaying.

## Projection and output

The camera looks down −Z in a right-handed world with +Y up. Matrices are
column-major. `clip = P × V × M × position` uses a vertical FOV in radians
and 4:3 display aspect. The viewport is 640×448 with a 32-line PAL adjustment,
pending PAL verification. The canvas is centred on GS coordinate 2048, so its
origin is (1728, 1824) and the guard band reaches equally far on every side.
A half-pixel shift compensates for integer GS sample centres. XY rounds to
12.4 and depth is reversed to 16 bits with strict GREATER. Double CT32 with
PSMZ16S follows the pairing in
[gsKit initialization](https://github.com/ps2dev/gsKit/blob/19e43bcfb40a1ab76feab170385334122e0fe648/ee/gs/src/gsInit.c#L380-L383).

## 3D pipeline

[mesh.c](../runtime/ps2/ee/mesh.c) does per-instance and per-batch work only.
[draw.vcl](../runtime/ps2/ee/draw.vcl) does all per-vertex work.

**Mesh, then batches.** The model-view-projection matrix is multiplied on VU0.
The mesh sphere is tested first, with a bound from the matrix row lengths that
can only err towards "not inside". A single-batch mesh that is clear of the
near, far and guard planes, and a larger one that is wholly in view, draws every
batch unclipped and no object planes are built. Otherwise the frustum and
guard-band planes are brought into object space (unnormalised: a sphere test
compares squared distances) and each batch sphere is tested. A batch wholly
outside a frustum plane is skipped. A batch that keeps clear of the near plane,
the far plane and the guard band runs without outcodes or clipping. Any other
batch takes the clipping path. `mesh_init` checks that the mesh and batch
spheres contain their vertices and refuses the PAK otherwise, because a wrong
sphere would skip the clipper.

**Per triangle on VU1.** Transform three corners. On the clipping path, reject
a triangle wholly outside one frustum plane. Cull back faces with the
determinant of (x, y, w), which is valid for corners behind the eye, unless
the instance is double sided. Then colour: stream (or white) × instance colour,
for `P2E_MAT_LIT` × ambient plus sun from the world normal, clamped. Fog is
computed per corner from view depth. A triangle with a corner outside the near,
far or guard planes goes through Sutherland–Hodgman against all six (at most
nine corners). Intersections are always computed from the inside end, so two
triangles sharing an edge get the same point. The result is projected and
written as PACKED `ST`, `RGBAQ`, `XYZF2`. The guard band is ±6 NDC
horizontally and ±8 vertically; GS scissoring handles everything inside it.

**Materials.** One A+D packet per change, sent by VIF1 DIRECT after FLUSH:
`TEX0`, `TEST` (alpha test keeps texels at or above half alpha, scaled by the
instance alpha), `ZBUF` (masked for blend and additive), `ALPHA` (source over
or additive), `FOGCOL` (black for additive) and `PRIM` (Gouraud, FGE unless
`NO_FOG` or the scene has no fog). The shared code already orders blended
instances back to front.

**Chain.** [vu.c](../runtime/ps2/ee/vu.c) builds a source chain in two 64 KiB
segments, one filling while the other is sent. Vertex streams are REF tags into
the PAK, so the EE copies no vertices. Input batches are double buffered
through TOPS and the output through two XGKICK packets. Per-instance constants
follow FLUSHE. An instance with the same flags, texturing and tint as the one
before it sends only its MVP and, when lit, its world matrix. A FLUSHA and a
changing MARK token end the frame. DMA and MARK waits are bounded and report
failure.

**Mesh lists.** For a mesh drawn whole and unclipped, the batch tags are built
once per mesh, lit or unlit, into a 64 KiB static buffer (ending in RET) and the
frame's chain holds one CALL to them. A mesh that no longer fits in the buffer
is emitted batch by batch, as clipped and partly culled meshes are.
`chain_qw` counts the called quadwords, so it stays the DMA total.

| VU1 data quadwords | Contents |
|---|---|
| 0–15 | Instance: MVP, viewport, flags, tint, normal matrix, light, fog |
| 16–28 | Frame: clip planes, GIF tag, constants |
| 29–30 | Triangle counters, output buffer, saved registers |
| 64–641 | Two input batches: header, 72 positions, UVs, normals, colours |
| 642–701 | Two clipper polygons of ten vertices |
| 702–1023 | Two output packets of up to 51 vertices |

[vu_layout.h](../runtime/ps2/ee/vu_layout.h) is the source of these addresses.
The microprogram is about 580 instruction pairs of the 2,048 available, loaded
by MPG blocks of 256. The VU counters are 16 bit, so the `P2E render` triangle
figures wrap above 65,535 in a frame.

**EE reference.** `P2E_EE_ONLY` performs the same steps in the same order on
the EE and sends the same vertex layout through DIRECT. It keeps the
classification, so only the per-vertex processor differs. In PCSX2 the two
produced identical pictures at every tested viewpoint. It is a reference and a
fallback for debugging, not fast enough for 60 FPS at the demo's start view.

**Differences from the desktop preview.** GS interpolates colour and fog
linearly in screen space, depth has 16 bits against 24, and filtering and
rounding differ. Fog on a large unsplit triangle shows it: a 60 m test wall
seen obliquely from 2.5 m was visibly darker than in the preview. The cooker
splits baked geometry to 2 m edges; other large meshes should be modelled with
enough vertices. Decals 2 cm above a floor can z-fight far away: with near 0.1
a Z16 step at 15 m is about 3.4 cm.

One `P2E render` line a second reports meshes (and `hidden` ones skipped by the
shared code), batches culled, inside and clipping, triangles in, out and
clipped, chain size, EE build time and the time spent waiting for the chain.

## Textures and sprites

Upload all `P2TX` entries once. Linear top-down CT32, T8 and low-nibble-first
T4 pixels go through BITBLTBUF and IMAGE transfers. DBW and TBW use 64-texel
units rounded up to even for indexed images. The transfer rectangle keeps
the actual dimensions. A partial final quadword is zero-padded in staging.
TEXFLUSH and FINISH precede sampling. The allocator checks the complete
working set against the remaining 1,296 KiB. There is no eviction or mip chain.

The CT32 palettes follow the image pages, with four-block T8 palettes first
and one-block T4 palettes next. CSM1 uses a 16×16 upload for T8 with the
second and third groups of eight swapped in each 32 entries, and 8×2 in
index order for T4. Each indexed TEX0 specifies RGBA modulation and CLD=1
to reload the palette on bind. Mesh DIRECT packets and 2D PATH3 draws
share this TEX0 table and the existing GS tests and blending equations.

Bilinear repeat uses straight alpha, GS alpha 0-128 and textured tint unity
128. Zero alpha fails before depth writes. 2D items use +Y and +V down from the
top left, always-pass depth, masked Z writes and source-over blending. The GS
also supports untextured draws here. See the
[source audit](research/ps2-references.md) for SDK dependencies.

## 2D path

The shared code clips axis-aligned quads to the canvas and hands the backend
batches of up to 64 with one texture and tint. Each quad is one GS sprite: two
`ST`/`XYZ2` pairs in a REGLIST with Q fixed at 1. Depth, texture, primitive and
colour registers are written only when they change. Corners use the same
half-pixel origin as the triangle path, so shared tile edges round identically.
Mirroring is `u0 > u1`, or `v0 > v1` for a negative Y scale.

A rotated sprite is one four-vertex outline clipped on the EE against the four
XY planes and drawn as a triangle fan, so no diagonal is clipped twice. `sprites` counts
quads and rotated sprites, `batches` counts `draw_quads` calls, and `triangles`
includes the rotated sprites' triangles.
