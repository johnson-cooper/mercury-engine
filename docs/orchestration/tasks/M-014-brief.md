# M-014 cooked glyph atlas and text layout

Read AGENTS.md, both Mercury specifications (section 9 of the master prompt), C1 and C9 in
`docs/INTERFACE_CONTRACTS.md`, and the text path: `P2eText` in `format.h`, `draw_text_item` in
`render.c`, its validation in `pak.c`, and how the cooker and editor author text.

Replace the ASCII 32..95, 31-character limit with cooked proportional fonts, per contract C9.
Menus and focus navigation are M-029 and are not part of this task.

## Deliverables

1. PAK 7 as C9 describes, with loader validation that rejects every malformed field before use.
2. Cooker: rasterize a project TTF with `stb_truetype` (already in the pinned stb sources) into
   an indexed atlas and a glyph table. Deterministic on one platform. Clear errors for a missing
   font, a missing glyph, an atlas that does not fit and an over-long string.
3. Runtime (shared): UTF-8 decoding with a replacement glyph for invalid input, proportional
   advance, `\n`, word wrap at a width, left/center/right alignment, the existing `{c}`, `{t}`
   and `{vN}` expansions. Bounded stack use, no allocation.
4. Editor: import a font, choose it on a text component, set size/wrap/alignment; the Game view
   shows the same layout.
5. Projects using the 16x4 bitmap font keep loading and keep their picture.

## Acceptance

- Host tests: layout (wrap, alignment, UTF-8 and invalid bytes), loader rejection cases,
  cooker errors, and an unchanged draw list for a legacy bitmap-font scene.
- Golden fixtures updated as `tests/fixtures/README.md` says. MSVC editor build without
  warnings; CTest passes.
- PS2Build GCC links the runtime without warnings; report EE size change and atlas GS pages.
- Add the sample font with its licence to `THIRD_PARTY_NOTICES.md`. Suggested: ProggyClean or
  Roboto from the pinned Dear ImGui sources. Commit no other third-party asset.

## Ownership

`runtime/common/**`, `cooker/**`, `editor/**` for text and fonts, `runtime/ps2/ee/renderer.c`
only if the atlas needs it, `tests/**` except `tests/unit/net`, `CMakeLists.txt` test lines,
`THIRD_PARTY_NOTICES.md`, user docs for text, and `tasks/M-014-progress.md`. Do not edit
`runtime/net/**` or the shared orchestration records. Ask before changing the C9 layout.

No PCSX2 MCP and no emulator; the coordinator runs PCSX2. Serial or `--parallel 2` builds.
Commit in steps and report with worker_done.
