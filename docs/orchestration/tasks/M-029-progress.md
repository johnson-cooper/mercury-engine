# M-029 worker progress

Started at 7dccc47 with a clean tree. The orchestration checker flags the
worker branch and worktree missing from the coordinator's WORKERS record.

Implemented shared focus, text tint and activation, converted the Lantern
Keeper title, and added host and emulator coverage. Simultaneous d-pad edges
use Up, Down, Left, Right priority. Wrap chooses the farthest opposite axial
position, with lower entity index breaking a tie.

The first full MSVC and sanitizer test runs passed. The initial emulator run
used a cooker built during implementation with a stale embedded script.
Explicit CMake reconfiguration refreshed it. The final tag lookup uses a
256-byte stack bitmap to scan tags once, plus a 128-byte item list.

Validation outputs are in build/m029-*.log, WSL /var/tmp/mercury-M029-asan,
and runtime/ps2/build/ (m029-baseline, play-*, and compare-*).

## Host and gameplay results

- MSVC x64 19.44.35228.0 Release, editor enabled. Ran CMake configure with
  the pinned FetchContent paths, then `cmake --build build --config Release
  --parallel 4` and `ctest --test-dir build -C Release --output-on-failure`.
  Zero MSVC warnings and 28/28 tests passed. Logs are
  build/m029-release-final-build.log and build/m029-release-final-test.log.
- WSL GCC 15.2.0 Debug, Ninja, `-DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF`,
  with the pinned JSON, stb and cgltf sources. Ran `cmake --build
  /var/tmp/mercury-M029-asan -j 4` and `ctest --test-dir
  /var/tmp/mercury-M029-asan --output-on-failure`. All 25 tests passed
  under ASan and UBSan. Logs are build/m029-asan-final-*.log.
- `node tests/emulator/gameplay.mjs build/Release/p2cook.exe` selected Continue
  with Down then Cross. It restored two lit lanterns and zero wins from the
  save, after completing the garden with three lit lanterns and one win.
  The private PCSX2 run finished at frame 989. The PS2Build GCC link had zero
  warnings. Evidence is in runtime/ps2/build/play-QAHKv1 and
  build/m029-gameplay-final.log.
- The unwrapped Lantern Keeper EE ELF built with `ps2build build --toolchain gcc`
  grew from 315,116 to 316,660 bytes of text (+1,544). Data is 268,316 bytes
  and BSS is 10,394,660 bytes in both builds. The EE compiler measured
  `sizeof(P2eWorld)` as 1,160 before and 1,168 after (+8 bytes). The menu
  allocates no world arena bytes. Baseline and candidate ELF locations are
  runtime/ps2/build/m029-baseline/stage/build/bin and
  runtime/ps2/build/compare-FfZo23/stage/build/bin.

## Title picture and handoff

`node tests/emulator/compare.mjs build/Release/p2cook.exe
build/editor/Release/mercury-engine.exe --menu` passed against PCSX2 draw
frame 120 and the editor's Game view in Play mode. Both drew the highlight
only on New Game. Mean channel difference was 0.68/255, and 1.05% of
pixels differed by more than 24 in at least one channel. The one-pixel
bitmap strokes had 0.612 exact thresholded overlap. The menu test uses
0.55 overlap and explicitly checks the highlighted row on both captures.
The existing cooked-font case retains its 0.70 threshold.

The comparison is at runtime/ps2/build/compare-ytBLX2/menu.png and its
run log is build/m029-picture-pass.log. The private instance is stopped.
Next, the coordinator can review and merge the task branch and run the
full emulator suite. Retail console validation is pending.
