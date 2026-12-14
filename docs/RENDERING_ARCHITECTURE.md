# PS2 rendering and frame loop

[Interface contracts](INTERFACE_CONTRACTS.md) and
[format.h](../runtime/common/include/p2e/format.h) own the ABI.
[Build instructions](BUILD_SYSTEM.md) cover both the VU1 default and the
`P2E_EE_ONLY` reference configuration. See [validation](HARDWARE_VALIDATION.md)
for PCSX2 observations and [memory budgets](MEMORY_BUDGETS.md) for limits.

## Boot and frame ownership

[main.c](../runtime/ps2/ee/main.c) opens the sibling `GAME.PAK` using the SDK
working directory. It checks file length before reading in chunks up to 64 KiB
into a 64-byte aligned, 9 MiB resident buffer. `p2e_pak_open` validates the
data before `p2e_world_init` populates a separate 256 KiB arena. All asset
pointers refer to the immutable buffer for the life of the game. There is
one world and one renderer. Startup loads ROM SIO2MAN and PADMAN for port 1.

Each present samples the pad once. Digital bits become active-high and the
four analog axes use a 12-count dead zone around 128. An unstable or absent
pad gives neutral input. The code requests analog mode if needed. The shared
update drives the player, triggers and scene changes from `P2eInput`; a scene
change reuses the arena and keeps the PAK and uploaded textures.

A 64-bit SDK bus timer advances the simulation by integer steps of
`kBUSCLK / 60` ticks. Up to four `p2e_world_update` calls receive 1/60 s
each. Excess whole steps increment `dropped` and the fractional remainder
carries forward. Rendering happens even on a zero-update frame. Heartbeats
sample every 60 presents. `frame_us` includes pad polling through VSync
and excludes the subsequent log call.

[renderer.c](../runtime/ps2/ee/renderer.c) clears the back buffer to scene RGB
and depth zero, then passes a `P2eRenderer` table to `p2e_world_draw`. The
first visible invertible camera selects the view. Meshes are drawn first, then
the 2D items in cooked draw order. The renderer latches errors and stops packet emission.
After GS FINISH and vertical blank it switches the filtered display to the
completed buffer. A returned failure prints the reason and transfers control
to the SDK debug screen until restart. SDK calls that hang or a failed GS
may prevent this terminal path from displaying.

## Projection and the EE reference

The camera looks down −Z in a right-handed world with +Y up. Matrices are
column-major. `clip = P × V × M × position` uses a vertical FOV in radians
and 4:3 display aspect. Both sides render. The viewport is 640×448 with
a 32-line PAL adjustment, pending PAL verification. The GS XY origin is
2048,2048. A half-pixel shift compensates for integer GS sample centers.
The backend rounds to 12.4 XY and reverses depth to 16 bits with strict
GREATER. A near fragment wins over a farther one. Depth zero fails the test
at the far endpoint. Double CT32 with PSMZ16S follows the pairing in
[gsKit initialization](https://github.com/ps2dev/gsKit/blob/19e43bcfb40a1ab76feab170385334122e0fe648/ee/gs/src/gsInit.c#L380-L383).

EE geometry clips triangles before division against all six homogeneous
planes, starting at the near plane. Sutherland–Hodgman interpolates UVs
and clip coordinates at crossings. A convex triangle gains at most one
vertex per plane. Two checked nine-vertex scratch arrays suffice. The
remaining polygon becomes a triangle fan with Q = 1/w and ST = UV × Q.
A 4,096-quadword PATH3 buffer reserves full primitives before writing
A+D commands and flushes before capacity. `clipped` counts partially
clipped input triangles that survive. `triangles` counts emitted triangles
including sprites.

## VU1 dispatch

The v1 unlit path reads positions and UVs, skipping normals. The three
float4 streams cost 48 bytes per expanded vertex in the PAK. During load
[vu.c](../runtime/ps2/ee/vu.c) computes an axis-aligned box directly from
validated vertices and checks UV.z = 1. A supplied radius cannot bypass
clipping. The EE tests all eight box corners in homogeneous space against
the six planes with a small inward margin and positive w. Only a fully
interior box qualifies. Any uncertain or intersecting mesh uses the EE
path in full. Empty meshes emit no triangles.

[inside.vcl](../runtime/ps2/ee/inside.vcl) compiled to 384 bytes including
padding, or 48 instruction pairs. A checked VIF1 MPG transfer uploads it at
boot. The uploader accepts one MPG of at most 256 pairs. The program
transforms vertices, computes reciprocal w, converts to viewport coordinates
and emits one PACKED GIF packet using XGKICK. The cooked batch count is a
multiple of three through 72 vertices. The last batch may be shorter.

| VU1 data quadwords | Contents |
|---|---|
| 0–3 | MVP columns |
| 4–5 | Viewport scale and offset |
| 6–8 | Tint, vertex count N, GIF tag |
| 9 to 9+N−1 | Position float4 |
| 9+N to 9+2N−1 | UV float4, last possible address 152 |
| 160 | Output GIF tag |
| 161 to 161+3N−1 | ST, RGBAQ, XYZ2 per vertex, last possible address 376 |

The EE completes PATH3 state with FINISH before PATH1. One aligned 155-QW
staging buffer holds a V4_32 UNPACK command, up to 153 payload QWs and a
command tail. Normal DMA sends the copied streams. MSCAL starts the program.
FLUSHA precedes a changing MARK token. Bounded DMA and MARK waits guard
buffer reuse and the next PATH3 submission. This serial approach leaves
headroom in VU1 data memory. Direct REF chains, overlapping slots and
material sorting require separate correctness and timing trials.

## Textures and sprites

Upload all `P2TX` entries once. Linear top-down CT32 pixels go through
BITBLTBUF and IMAGE transfers with TBW padded to 64-pixel units. A partial
final quadword is zero-padded in staging. TEXFLUSH and FINISH precede
sampling. The allocator reserves whole pages within the remaining 1,296 KiB
and fails visibly on overflow. There is no eviction, CLUT or mip chain.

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

A rotated sprite is one four-vertex outline clipped against the four XY planes
and drawn as a triangle fan, so no diagonal is clipped twice. `sprites` counts
quads and rotated sprites, `batches` counts `draw_quads` calls, and `triangles`
includes the rotated sprites' triangles.
