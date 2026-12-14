.syntax new
.name inside
.init_vf_all
.init_vi_all
  --enter
  --endenter
; QW 0-3 MVP, 4-5 viewport in GS units, 6 packed color, 7 count, 8 GIFtag.
; Only submit batches whose complete bounds are inside all six clip planes.
  lq cx, 0(vi00)
  lq cy, 1(vi00)
  lq cz, 2(vi00)
  lq cw, 3(vi00)
  lq scale, 4(vi00)
  lq origin, 5(vi00)
  lq tint, 6(vi00)
  ilw.x left, 7(vi00)
  lq tag, 8(vi00)
  iaddiu kick, vi00, 160
  sq tag, 0(kick)
  iaddiu dst, kick, 1
  iaddiu pos, vi00, 9
  iadd tex, pos, left
draw:
  lq point, 0(pos)
  lq uv, 0(tex)
  mul acc, cx, point[x]
  madd acc, cy, point[y]
  madd acc, cz, point[z]
  madd clip, cw, vf00[w]
  div q, vf00[w], clip[w]
  mul.xyz ndc, clip, q
  mul stq, uv, q
  mul acc, origin, vf00[w]
  madd.xyz screen, scale, ndc
  ftoi0.xyz pixel, screen
  sq stq, 0(dst)
  sq tint, 1(dst)
  sq.xyz pixel, 2(dst)
  isw.w vi00, 2(dst)
  iaddiu pos, pos, 1
  iaddiu tex, tex, 1
  iaddiu dst, dst, 3
  iaddi left, left, -1
  ibne left, vi00, draw
  xgkick kick
  --exit
  --endexit
.END
