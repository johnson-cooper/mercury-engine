# M-014 report

Base cea6d30. Implemented PAK 7 font assets, font and atlas validation for
full and scene-streamed PAKs, indexed TrueType cooking, shared layout and
editor authoring. The cooker packs each scene's used characters into one atlas
per selected font at a nominal 32-pixel line height. The legacy bitmap path
retains its 31 visible source bytes, uppercasing, positions and UVs. The PAK 5
and 6 oracles remain frozen and the PAK 7 recook is 69,632 bytes.

## Evidence

- MSVC Release editor build completed with no compiler warnings using
  cmake --build build --config Release --parallel 2. CTest passed 26/26 with
  ctest --test-dir build -C Release --output-on-failure. Logs are
  m014-verify-build.log and m014-ctest.log in the system temp directory.
- core.text covers the legacy draw list, proportional advances, UTF-8,
  substitutions, line breaks, wrapping and all three alignments. It exercises
  full and streamed loading, malformed fields, missing fonts and glyphs,
  atlas overflow, overlong strings, and repeatable cooking.
- python tests/fixtures/inspect_pak6.py and python tests/fixtures/inspect_pak7.py
  pass. The latter matches both golden legacy text records and the draw arrays.
  python tests/fixtures/check_export_elf.py build/Release/p2cook.exe
  runtime/ps2/build/m014-font/bin/game.elf passes folder and ISO export checks.
- From runtime/ps2, ps2build build --toolchain gcc -o build/m014-font links
  without warnings. Compared with build/m014-baseline using the SDK size tool,
  EE text increased by 3,408 bytes (305,780 to 309,188). EE data (268,316 bytes)
  and BSS (10,394,660 bytes) are unchanged.
- The Roboto fixture cooks to a 128 x 64 PSMT4 atlas. It uses one 8 KiB
  texture page and one 256-byte CLUT block packed into a palette page.
  With this fixture's sole palette, the full GS reservation is 16 KiB.

## Handoff

Integration review, private emulator visual checks and retail hardware validation
remain pending. This worker did not launch the emulator. The orchestration
checker reports the dispatched branch and worktree as missing from WORKERS
and the code commits as newer than the coordinator's sync point.

## M-031 follow-up in progress

Implemented per-entry editor texture slots, empty PAK entry rejection, TrueType table
damage checks, legacy bitmap input and diagnostics, cooked-text picking bounds, and
font atlas budget rows. Added focused regression cases in core.text and core.golden.
Build output for the follow-up uses build, build/m014-asan and runtime/ps2/build/m014-review.
Next finish Release and ASan CTest, verify the fixture and export, and record results.

## M-031 follow-up results

Verified source at df64f00, building on 92a74f4 and ed522ff.

- The editor keeps texture handles by cooked PAK entry. A headless two-scene
  test cooks different atlases with the same authored font ID and exercises the
  editor's lookups. Font atlases show their fixed format in the budget panel, with
  one ImGui ID per row. Cooked selection rectangles use the shared layout's ink
  bounds, including explicit breaks and aligned text left of its anchor.
- Full and resident-only PAK opens reject empty entries of all kinds. Regression
  tests exercise foreign, mixed-residency and orphaned font groups, atlas
  texture marking, and valid ordinary textures with invalid atlas dimensions or
  format. The legacy test also checks a substitution crossing byte 31.
- The cooker rejects damaged cmap subtable offsets, invalid or decreasing loca
  offsets and short hmtx tables before calling stb_truetype. Both font docs
  explain the trusted-fonts limit. The bitmap editor uses a 31-byte single-line
  input and the cooker warns on truncation.
- core.text now checks truncated, overlong, surrogate and bad-continuation UTF-8,
  valid missing characters, independent flag and scalar failures, over-wide
  glyph progress, wrap at a newline, source/metric rejections and a bounded PAK
  mutation run. The test has a 30-second timeout for progress regressions.

MSVC Release built without warnings with cmake --build build --config Release
--parallel 2. CTest passed 26/26 with ctest --test-dir build -C Release
--output-on-failure. The editor-off MSVC AddressSanitizer RelWithDebInfo build
used P2E_ASAN=ON and /DEBUG /INCREMENTAL:NO. With the MSVC Hostx64/x64 runtime
directory on PATH, ctest --test-dir build/m014-asan -C RelWithDebInfo
--output-on-failure passed 23/23 with no sanitizer findings. Final logs are
m014-followup-host-recheck.log, m014-followup-host-result.log,
m014-followup-asan-recheck.log and m014-followup-asan-recheck-result.log
in the system temporary directory.

From runtime/ps2, ps2build generate --toolchain gcc -o build/m014-review
and the SDK ninja.exe -C build/m014-review -j 2 linked without warnings.
EE text is 309,324 bytes, up 136 bytes from 835c3e8 and 3,544 from the
pre-M-014 baseline. Data and BSS are unchanged. The Roboto fixture still uses
one GS texture page and one CLUT block. Both golden inspection scripts and
check_export_elf.py passed against the follow-up build.

All seven findings were addressed within the trusted-fonts decision. Full
arbitrary-TTF validation is outside the agreed scope. Editor atlas and bounds
regressions were verified on the host without a window. Integration review,
private emulator and retail visual checks remain pending.
