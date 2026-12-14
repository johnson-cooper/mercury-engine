; One batch of up to 72 vertices (24 triangles) per MSCAL: transform, reject,
; cull, light, fog, clip against the near and far planes and the guard band,
; and XGKICK packed ST/RGBAQ/XYZF2 triangles. mesh.c mirrors this arithmetic
; for the EE path; change both together.
;
; VCL has no preprocessor: each `; @NAME` number is that vu_layout.h value
; (node tests/emulator/vu_layout.mjs). VCL 0.1.0 once filled a branch delay
; slot with a fall-through instruction whose result the loop still needed, so
; after editing read the `vcl -S` output around every branch.
.syntax new
.name draw
.init_vf_all
.init_vi_all
  --enter
  --endenter

  xtop base
  ilw.x left, 0(base)  ; @VU_IN_HEADER
  iaddiu in, base, 1  ; @VU_IN_POSITION
  iaddiu color, base, 217  ; @VU_IN_COLOR
  ilw.z step, 0(base)  ; @VU_IN_HEADER
  ibne step, vi00, colorReady
  iaddiu color, vi00, 25  ; @VU_WHITE
colorReady:
  ilw.z outbase, 29(vi00)  ; @VU_COUNTERS
  ibne outbase, vi00, outReady
  iaddiu outbase, vi00, 702  ; @VU_OUT_A
outReady:
  iaddiu outn, vi00, 0

  lq cx, 0(vi00)  ; @VU_MVP+0
  lq cy, 1(vi00)  ; @VU_MVP+1
  lq cz, 2(vi00)  ; @VU_MVP+2
  lq cw, 3(vi00)  ; @VU_MVP+3

triangle:
  xtop base
; Stage 1: clip space positions and outcodes of the three corners.
  iaddiu allF, vi00, 0xf0
  iaddiu allN, vi00, 0xc0
  iaddiu any, vi00, 0
  iaddiu signF, vi00, 0xf0
  iaddiu signN, vi00, 0xc0
  ilw.y full, 0(base)  ; @VU_IN_HEADER
  lq colx, 27(vi00)  ; @VU_COLX
  lq coly, 28(vi00)  ; @VU_COLY
  lq guard, 26(vi00)  ; @VU_GUARD
  lq point, 0(in)
  mul acc, cx, point[x]
  madd acc, cy, point[y]
  madd acc, cz, point[z]
  madd clip, cw, vf00[w]
  sq clip, 642(vi00)  ; @VU_POLY_A+0
  ibeq full, vi00, corner0
; Signed distances; a set sign bit means outside that plane.
  mul acc, colx, clip[x]
  madd da, coly, clip[y]
  add dist, da, clip[w]
  fmand code, signF
  iand allF, allF, code
  mul acc, colx, clip[z]
  madd da, vf00, vf00[x]
  add.xy dist, da, clip[w]
  fmand code, signN
  iand allN, allN, code
  ior any, any, code
  mul acc, colx, clip[x]
  madd da, coly, clip[y]
  mul gw, guard, clip[w]
  add dist, da, gw
  fmand code, signF
  ior any, any, code
corner0:
  lq point, 1(in)
  mul acc, cx, point[x]
  madd acc, cy, point[y]
  madd acc, cz, point[z]
  madd clip, cw, vf00[w]
  sq clip, 645(vi00)  ; @VU_POLY_A+3
  ibeq full, vi00, corner1
; Signed distances; a set sign bit means outside that plane.
  mul acc, colx, clip[x]
  madd da, coly, clip[y]
  add dist, da, clip[w]
  fmand code, signF
  iand allF, allF, code
  mul acc, colx, clip[z]
  madd da, vf00, vf00[x]
  add.xy dist, da, clip[w]
  fmand code, signN
  iand allN, allN, code
  ior any, any, code
  mul acc, colx, clip[x]
  madd da, coly, clip[y]
  mul gw, guard, clip[w]
  add dist, da, gw
  fmand code, signF
  ior any, any, code
corner1:
  lq point, 2(in)
  mul acc, cx, point[x]
  madd acc, cy, point[y]
  madd acc, cz, point[z]
  madd clip, cw, vf00[w]
  sq clip, 648(vi00)  ; @VU_POLY_A+6
  ibeq full, vi00, corner2
; Signed distances; a set sign bit means outside that plane.
  mul acc, colx, clip[x]
  madd da, coly, clip[y]
  add dist, da, clip[w]
  fmand code, signF
  iand allF, allF, code
  mul acc, colx, clip[z]
  madd da, vf00, vf00[x]
  add.xy dist, da, clip[w]
  fmand code, signN
  iand allN, allN, code
  ior any, any, code
  mul acc, colx, clip[x]
  madd da, coly, clip[y]
  mul gw, guard, clip[w]
  add dist, da, gw
  fmand code, signF
  ior any, any, code
corner2:

  ibeq full, vi00, facing
  ibne allF, vi00, nextTriangle
  ibne allN, vi00, nextTriangle

facing:
; Homogeneous back-face test on (x, y, w): valid with corners behind the eye.
  ilw.x cull, 6(vi00)  ; @VU_FLAGS
  ibeq cull, vi00, attributes
  lq c0, 642(vi00)  ; @VU_POLY_A+0
  lq c1, 645(vi00)  ; @VU_POLY_A+3
  lq c2, 648(vi00)  ; @VU_POLY_A+6
  move.xy h0, c0
  move.xy h1, c1
  move.xy h2, c2
  mr32.z h0, c0
  mr32.z h1, c1
  mr32.z h2, c2
  opmula.xyz acc, h1, h2
  opmsub.xyz normal, h2, h1
  mul.xyz det, h0, normal
  add.x det, det, det[y]
  add.x det, det, det[z]
  iaddiu code, vi00, 0x80
  fmand code, code
  ibne code, vi00, nextTriangle

attributes:
; Stage 2: colour (with light), texture coordinates and fog per corner.
  lq tint, 7(vi00)  ; @VU_TINT
  lq cmax, 8(vi00)  ; @VU_CMAX
  lq fog, 15(vi00)  ; @VU_FOG
  iaddiu vert, vi00, 642  ; @VU_POLY_A
  iadd source, in, vi00
  iadd paint, color, vi00
  ilw.z step, 0(base)  ; @VU_IN_HEADER
  ilw.y lit, 6(vi00)  ; @VU_FLAGS
  iaddiu k, vi00, 3
attribute:
  lq raw, 0(paint)
  itof0 shade, raw
  mul shade, shade, tint
  ibeq lit, vi00, unlit
  lq wx, 9(vi00)  ; @VU_WORLD+0
  lq wy, 10(vi00)  ; @VU_WORLD+1
  lq wz, 11(vi00)  ; @VU_WORLD+2
  lq n, 144(source)  ; @VU_IN_NORMAL-VU_IN_POSITION
  mul acc, wx, n[x]
  madd acc, wy, n[y]
  madd wn, wz, n[z]
  lq sundir, 14(vi00)  ; @VU_SUNDIR
  mul.xyz ndl, wn, sundir
  add.x ndl, ndl, ndl[y]
  add.x ndl, ndl, ndl[z]
  mul.xyz len, wn, wn
  add.x len, len, len[y]
  add.x len, len, len[z]
  rsqrt q, vf00[w], len[x]
  mul.x ndl, ndl, q
  max.x ndl, ndl, vf00[x]
  lq ambient, 12(vi00)  ; @VU_AMBIENT
  lq sun, 13(vi00)  ; @VU_SUN
  mul.xyz acc, ambient, vf00[w]
  madd.xyz light, sun, ndl[x]
  mul.xyz shade, shade, light
unlit:
  mini shade, shade, cmax
  lq clip, 0(vert)
  lq uv, 72(source)  ; @VU_IN_UV-VU_IN_POSITION
  sub.w depth, vf00, vf00
  add.w depth, depth, fog[x]
  sub.w depth, depth, clip[w]
  mul.w depth, depth, fog[y]
  add.w depth, depth, fog[z]
  max.w depth, depth, vf00[x]
  mini.w depth, depth, fog[w]
  move.xy stq, uv
  add.z stq, vf00, vf00[w]
  move.w stq, depth
  sq stq, 1(vert)
  sq shade, 2(vert)
  iaddiu vert, vert, 3
  iaddiu source, source, 1
  iadd paint, paint, step
  iaddi k, k, -1
  ibne k, vi00, attribute

  iaddiu poly, vi00, 642  ; @VU_POLY_A
  iaddiu corners, vi00, 3
  ibeq any, vi00, emit

; Sutherland-Hodgman against the six planes. Intersections are always computed
; from the inside end, so triangles sharing an edge agree exactly.
  isw.x in, 30(vi00)  ; @VU_SCRATCH
  isw.y color, 30(vi00)  ; @VU_SCRATCH
  isw.z left, 30(vi00)  ; @VU_SCRATCH
  iaddiu planes, vi00, 16  ; @VU_PLANES
plane:
  lq equation, 0(planes)
  iaddiu made, vi00, 0
  iaddiu write, vi00, 1314  ; @VU_POLY_A+VU_POLY_B
  isub write, write, poly
  iadd read, poly, vi00
  iaddi prev, corners, -1
  iadd todo, prev, prev
  iadd prev, todo, prev
  iadd prev, poly, prev
  lq a, 0(prev)
  mul dp, equation, a
  add.x dp, dp, dp[y]
  add.x dp, dp, dp[z]
  add.x dp, dp, dp[w]
  iaddiu code, vi00, 0x80
  fmand before, code
  move.x d0, dp
  iadd todo, corners, vi00
edge:
  lq b, 0(read)
  mul dp, equation, b
  add.x dp, dp, dp[y]
  add.x dp, dp, dp[z]
  add.x dp, dp, dp[w]
  iaddiu code, vi00, 0x80
  fmand after, code
  move.x d1, dp
  ibeq before, after, keep
  iaddiu code, vi00, 10  ; @VU_POLY_VERTICES
  ibeq made, code, keep
  ibne before, vi00, fromCurrent
  sub.x span, d0, d1
  div q, d0[x], span[x]
  lq p0, 0(prev)
  lq s0, 1(prev)
  lq t0, 2(prev)
  lq p1, 0(read)
  lq s1, 1(read)
  lq t1, 2(read)
  b interpolate
fromCurrent:
  sub.x span, d1, d0
  div q, d1[x], span[x]
  lq p0, 0(read)
  lq s0, 1(read)
  lq t0, 2(read)
  lq p1, 0(prev)
  lq s1, 1(prev)
  lq t1, 2(prev)
interpolate:
  sub delta, p1, p0
  mul delta, delta, q
  add p0, p0, delta
  sq p0, 0(write)
  sub delta, s1, s0
  mul delta, delta, q
  add s0, s0, delta
  sq s0, 1(write)
  sub delta, t1, t0
  mul delta, delta, q
  add t0, t0, delta
  sq t0, 2(write)
  iaddiu write, write, 3
  iaddiu made, made, 1
keep:
  ibne after, vi00, advance
  iaddiu code, vi00, 10  ; @VU_POLY_VERTICES
  ibeq made, code, advance
  lq p0, 0(read)
  lq s0, 1(read)
  lq t0, 2(read)
  sq p0, 0(write)
  sq s0, 1(write)
  sq t0, 2(write)
  iaddiu write, write, 3
  iaddiu made, made, 1
advance:
  iadd prev, read, vi00
  iadd before, after, vi00
  move.x d0, d1
  iaddiu read, read, 3
  iaddi todo, todo, -1
  ibne todo, vi00, edge

  iadd corners, made, vi00
  iaddiu code, vi00, 1314  ; @VU_POLY_A+VU_POLY_B
  isub poly, code, poly
  iaddi code, made, -3
  ibltz code, clippedAway
  iaddiu planes, planes, 1
  iaddiu code, vi00, 22  ; @VU_PLANES+6
  ibne planes, code, plane

  ilw.y code, 29(vi00)  ; @VU_COUNTERS
  iaddiu code, code, 1
  isw.y code, 29(vi00)  ; @VU_COUNTERS
  ilw.x in, 30(vi00)  ; @VU_SCRATCH
  ilw.y color, 30(vi00)  ; @VU_SCRATCH
  ilw.z left, 30(vi00)  ; @VU_SCRATCH
  b emit
clippedAway:
  ilw.x in, 30(vi00)  ; @VU_SCRATCH
  ilw.y color, 30(vi00)  ; @VU_SCRATCH
  ilw.z left, 30(vi00)  ; @VU_SCRATCH
  b nextTriangle

emit:
; Fan the polygon (3 to 9 corners) into the output packet, kicking it first if
; the fan would not fit. XGKICK waits for the previous one, so the buffer we
; switch to is free.
  iaddi code, corners, -2
  iadd need, code, code
  iadd need, need, code
  iadd code, outn, need
  isubiu code, code, 51  ; @VU_OUT_VERTICES
  isub code, vi00, code
  ibgez code, room
  lq tag, 22(vi00)  ; @VU_GIFTAG
  sq tag, 0(outbase)
  ilw.x code, 23(vi00)  ; @VU_ONE_EOP
  ior code, code, outn
  isw.x code, 0(outbase)
  xgkick outbase
  iaddiu code, vi00, 1565  ; @VU_OUT_SUM
  isub outbase, code, outbase
  iaddiu outn, vi00, 0
room:
  iadd dst, outn, outn
  iadd dst, dst, outn
  iadd dst, dst, outbase
  iaddiu dst, dst, 1
  lq scale, 4(vi00)  ; @VU_SCALE
  lq origin, 5(vi00)  ; @VU_OFFSET
  lq half, 24(vi00)  ; @VU_HALF
  iaddiu second, poly, 3
  iaddi fan, corners, -2
fanTriangle:
; The corners are 0, i-1 and i: `read` follows `after`.
  iadd read, poly, vi00
  iadd after, second, vi00
  iaddiu k, vi00, 3
fanVertex:
  lq clip, 0(read)
  lq stq, 1(read)
  lq shade, 2(read)
  div q, vf00[w], clip[w]
  mul.xyz ndc, clip, q
  mul.xyz st, stq, q
  mul.xyz acc, origin, vf00[w]
  madd.xyz screen, scale, ndc
  move.w screen, stq
  ftoi4 pixel, screen
  add shade, shade, half
  ftoi0 rgba, shade
  sq.xyz st, 0(dst)
  sq rgba, 1(dst)
  sq pixel, 2(dst)
  iaddiu dst, dst, 3
  iaddi k, k, -1
  iadd read, after, vi00
  iaddiu after, after, 3
  ibne k, vi00, fanVertex
  iaddiu outn, outn, 3
  iaddiu second, second, 3
  iaddi fan, fan, -1
  ibne fan, vi00, fanTriangle
  ilw.x code, 29(vi00)  ; @VU_COUNTERS
  iaddi fan, corners, -2
  iadd code, code, fan
  isw.x code, 29(vi00)  ; @VU_COUNTERS

nextTriangle:
  xtop base
  iaddiu in, in, 3
  ilw.z step, 0(base)  ; @VU_IN_HEADER
  iadd code, step, step
  iadd code, code, step
  iadd color, color, code
  iaddi left, left, -3
  ibgtz left, triangle

  ibeq outn, vi00, done
  lq tag, 22(vi00)  ; @VU_GIFTAG
  sq tag, 0(outbase)
  ilw.x code, 23(vi00)  ; @VU_ONE_EOP
  ior code, code, outn
  isw.x code, 0(outbase)
  xgkick outbase
  iaddiu code, vi00, 1565  ; @VU_OUT_SUM
  isub outbase, code, outbase
done:
  isw.z outbase, 29(vi00)  ; @VU_COUNTERS
  --exit
  --endexit
.END
