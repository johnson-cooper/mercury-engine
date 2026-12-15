# M-003 report (worker, 2026-12-14)

Copied from the untracked `build/M-003-report.md` of the `mercury-fixtures` worktree. Defects 3 to 5
were fixed in M-004; 1 and 2 are B-003 and B-004 in `../BLOCKERS.md`.

# M-003 report

Branch johnson-cooper/mercury-fixtures, base f412369. Not pushed or merged. No emulator used.

## Commits
89e138e split core tests per area
ad04d69 golden project, GAME.PAK, headless test
3640a00 replay determinism
ac87861 JSON round trip and unknown data
8bb2760 collision fixtures

## Commands and results (TEMP and TMP = <worktree>/build/tmp)
"C:/Program Files/CMake/bin/cmake.exe" -S . -B build
cmake --build build --config Release --clean-first --parallel   -> ok, 0 compiler warnings (MSVC)
ctest --test-dir build -C Release --output-on-failure           -> 21/21 passed (core.* 17, headless, document, ui, compiler)
Baseline before the change: ctest 4/4, 0 warnings.
WSL Ubuntu, g++ 15.2 -Wall -Wextra, compiled by hand (not through CMake): p2e_tests and headless pass.
  5 -Wmissing-field-initializers warnings, all on lines carried over unchanged from test_core.cpp.
Same with -fsanitize=address,undefined and leak detection: every area and headless pass.
Not run: Clang, macOS, the editor session of CI, any emulator or console.

## No check lost
244 CHECK call sites before and after with identical expression text.
The moved areas execute the same 220 expressions, 5271 times, as the old runner (logged with P2E_CHECK_LOG).

## Fixtures
tests/fixtures/golden/GAME.PAK 69632 bytes; project about 90 KB, all 18 component types, original content.
Recooking on this machine gave identical bytes for the first version of the fixture; the test compares
asset table and section counts, not bytes.

## Behaves wrongly (recorded in tests, not fixed)
1. runtime/common/src/fps.c ground(): at the foot of a slope too steep to stand on, the walker sinks into the
   floor (-0.12 units at 55 deg, -0.05 at 60). Likely cause: it takes the nearest hit, rejects its normal and
   never looks past it to the floor.
2. A radius 0.05 walker at speed 100 (both allowed by the cooker) passes a 2 cm wall at 1/60 s from one side only.
3. sceneToJson drops the environment of a scene with no mesh.
4. A non-finite number is saved as null and the scene then fails to load.
5. A LOD list with a gap (mesh 0 first) moves the later level up on save.

## Current behaviour worth knowing (also asserted)
Unknown project keys, scene/entity keys and components are silently dropped on save (.meta keys survive).
A turned box collider collides as its axis-aligned bounds. A ray starting inside a box collider hits at 0 with a
zero normal. A ray lying in a plane does not hit it. A sphere wholly inside static geometry is not pushed out.
More than 32 sub-steps are never taken, so very long update steps tunnel in 2D and 3D (platforms use 1/60 s).

## Left for the coordinator
- docs/TESTING.md, DEVELOPMENT_STATUS.md and the audit still refer to test_core.cpp or "ctest 4/4".
- A PAK bump will fail core.golden and headless on purpose; tests/fixtures/README.md says what to do.

## Machine
C: fell from 5.8 GB free to 185 MB during the task. My builds and temp files were on E:. Probable but unconfirmed
cause: a first WSL attempt ran about 30 g++ at once and the Windows pagefile grew (10 GB allocated now).
ext4.vhdx is 7.2 GB; how much of that is new is unknown. A reboot should shrink the pagefile.
