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
