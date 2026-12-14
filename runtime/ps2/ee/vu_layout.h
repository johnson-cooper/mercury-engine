// VU1 data memory layout, in quadwords. Included by C and by draw.vcl, so
// preprocessor definitions only.
#ifndef PS2_VU_LAYOUT_H
#define PS2_VU_LAYOUT_H

// Per mesh instance, written while the microprogram is idle (FLUSHE).
#define VU_MVP 0       // 4 columns
#define VU_SCALE 4     // GS pixels per NDC unit (x, y, z), 0
#define VU_OFFSET 5    // GS pixel coordinates of NDC 0 (x, y, z), 0
#define VU_FLAGS 6     // int x: cull back faces, y: lit
#define VU_TINT 7      // vertex colour (0..255) to GS colour, per channel
#define VU_CMAX 8      // GS colour ceiling
#define VU_WORLD 9     // 3 columns, for normals
#define VU_AMBIENT 12
#define VU_SUN 13
#define VU_SUNDIR 14
#define VU_FOG 15      // end, scale, bias, 255: F = clamp((end - w) * scale + bias)
#define VU_INSTANCE_QW 16
// Written once per frame.
#define VU_PLANES 16   // 6 clip planes: near, far, then the guard band
#define VU_GIFTAG 22
#define VU_ONE_EOP 23  // int x: 0x8000 (EOP)
#define VU_HALF 24     // 0.5 in every field, to round colours
#define VU_WHITE 25    // int 255: the colour of meshes without a colour stream
#define VU_GUARD 26    // guard band factors (Gx, Gx, Gy, Gy)
#define VU_COLX 27     // (1, -1, 0, 0)
#define VU_COLY 28     // (0, 0, 1, -1)
#define VU_FRAME_QW 13 // VU_PLANES up to VU_COLY
// Written by the microprogram, zeroed at the start of each frame.
#define VU_COUNTERS 29 // int x: triangles sent, y: triangles clipped, z: output buffer
#define VU_SCRATCH 30  // int x, y, z: registers kept across the clipper

// Input batch, double buffered through TOPS.
#define VU_BASE 64
#define VU_IN_HEADER 0 // int x: vertices, y: needs clipping, z: colour step
#define VU_IN_POSITION 1
#define VU_IN_UV 73
#define VU_IN_NORMAL 145
#define VU_IN_COLOR 217
#define VU_IN_QW 289

// Clipper polygons: 10 vertices of (clip position, ST/fog, colour).
#define VU_POLY_A 642
#define VU_POLY_B 672
#define VU_POLY_VERTICES 10

// Two output packets: one GIF tag, then 3 quadwords per vertex.
#define VU_OUT_A 702
#define VU_OUT_B 863
#define VU_OUT_VERTICES 51
#define VU_OUT_SUM 1565 // VU_OUT_A + VU_OUT_B

// Guard band in NDC units. 320 * 6 and 224 * 8 pixels around 2048 stay inside
// the 0..4096 GS drawing space.
#define GUARD_X 6
#define GUARD_Y 8

#endif
