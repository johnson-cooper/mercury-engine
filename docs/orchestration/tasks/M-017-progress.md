# M-017 independent review of M-007

Reviewed [12ad884..1a1deff](https://github.com/johnson-cooper/mercury-engine/compare/12ad884...1a1deff)
at candidate 1a1deff34b50027fcf8f30f09662fda0939796f8 from the independent review
checkout based on 76d8687. Used the revised C1 from 8c4a1e1 in that checkout.
The candidate branch's copy of C1 predates the revision. Read AGENTS.md, both
Mercury prompts, HANDOFF.md, STATUS.md, TASKS.md, the interface contracts,
emulator instructions and the candidate M-007 progress report.

## Findings

1. **P2 — CLI export can produce an unbootable PAK 6 package while reporting success.**
   The documented command accepts a prebuilt ELF. It cooks PAK 6 and hands the
   supplied ELF straight to the folder or ISO packager. A PAK 5 ELF then rejects
   the exported PAK version. A PAK 6 ELF with an insufficient module profile
   likewise refuses the package at boot. The editor export builds the ELF from
   the project profile as part of the same operation. Document the matching
   runtime and feature-profile requirement in CLI help and release instructions.
   If export must reject mismatched builds before replacing a package, add a
   version/profile marker the packager can read from the staged ELF.
   Source inspection at the candidate: [cook.cpp:996](../../../tools/asset_cooker/cook.cpp#L996),
   [main.cpp:38](../../../tools/asset_cooker/main.cpp#L38),
   [main.cpp:49](../../../tools/asset_cooker/main.cpp#L49),
   [package.cpp:195](../../../tools/asset_cooker/package.cpp#L195),
   [package.cpp:206](../../../tools/asset_cooker/package.cpp#L206)
   and [README.md:213](../../../README.md#L213). Version rejection in the old
   loader is at 12ad884 runtime/ps2/ee/loader.c:82.

2. **P3 — An understated module mask can bypass the loader's profile check.**
   The parser enforces the mask's syntax and the audio dependency declared by
   the header. It accepts a PAK with known module requirements missing from
   that header. A focused check used the mixed golden PAK with the 3D
   requirement omitted and confirmed that the shared resident parser and
   support check both accepted the mask for a profile without 3D while a
   resident scene still described meshes. This is a malformed-input gap.
   The cooker sets the bit for those meshes and the shared parser meets C1's
   explicit mask-syntax checks. Consider checking lower-bound requirements
   already visible in resident data, such as mesh or camera sections for 3D,
   sound headers for audio and stream offsets for streamed music. Source-only
   checks can still declare additional requirements. The identity hash can
   stay a stored identifier, with no extra file reads.
   [pak.c:168](../../../runtime/common/src/pak.c#L168),
   [pak.c:301](../../../runtime/common/src/pak.c#L301),
   [pak.c:468](../../../runtime/common/src/pak.c#L468),
   [runtime.h:64](../../../runtime/common/include/p2e/runtime.h#L64)
   and [loader.c:97](../../../runtime/ps2/ee/loader.c#L97).

3. **P3 — Refresh the format and compatibility notes as part of integration.**
   The hardware guide still describes a 64-byte header, and the contract
   introduction still names PAK 5 as current. Mark C1 implemented when
   integrated and state that source projects can be recooked, existing exports
   keep the matched PAK and ELF, and version-1 saves stay compatible with the
   same game and scene IDs. The fixture README's command for historically
   generating GAME.PAK should identify the PAK 5 tool so it cannot be mistaken
   for a recipe using current p2cook. Add the cross-version save check below
   to regression coverage when practical.
   [PS2_HARDWARE.md:90](../../PS2_HARDWARE.md#L90),
   [INTERFACE_CONTRACTS.md:4](../../INTERFACE_CONTRACTS.md#L4)
   and [fixtures README:14](../../../tests/fixtures/README.md#L14).

Paths to candidate-only source refer to the reviewed commit. The commands below
used an archive of that commit in the independent checkout.

## Review coverage and results

- **Layout and identity.** Verified the 80-byte PAK header, preserved prefix and
  field offsets, 240-byte scene header, section numbers, 48-byte entity stride
  and 16-byte cooker alignment. The new resident descriptors are range-checked
  before reading the ID or order arrays, including 64-bit alignment. An
  in-range strictly increasing permutation with the same length as the dense
  table proves coverage, unique indices and nonzero distinct IDs. Lookup
  checks scene type and index bounds and performs a bounded binary search
  over unsigned 64-bit IDs. Cooker traversal still puts parents before
  children and the order comes from its sorted ID map.
  [format.h:428](../../../runtime/common/include/p2e/format.h#L428),
  [cook.cpp:208](../../../tools/asset_cooker/cook.cpp#L208),
  [cook.cpp:877](../../../tools/asset_cooker/cook.cpp#L877)
  and [pak.c:189](../../../runtime/common/src/pak.c#L189).
- **Entry points and streams.** Traced cooker CLI cook, budget and export,
  editor preview and staged export, shared parser and group loader, PS2 game
  boot and diagnostics, and the IOP streamed sound offsets. The feature gates
  precede world initialization. Full-file and resident-only input share the
  checked parser. The EE reads the 80-byte probe, resident data and selected
  group. The ID lookups remain usable before a group is read. Group and sound
  offsets stay sector aligned. The cooker writes the hash after finalizing the
  entry table, scene group headers, sound headers, payloads and padding. The
  repeated cook and streamed-payload changes are covered by the worker's
  streaming test in R-014. The hash identifies exact cooked bytes. Compiler
  differences in float baking can yield different bytes for the same source.
  [cook.cpp:947](../../../tools/asset_cooker/cook.cpp#L947),
  [loader.c:77](../../../runtime/ps2/ee/loader.c#L77),
  [ee/main.c:120](../../../runtime/ps2/ee/main.c#L120),
  [diag/main.c:176](../../../runtime/ps2/diag/main.c#L176)
  and [test_scale.cpp:267](../../../tests/unit/core/test_scale.cpp#L267).
- **Saves and budgets.** Confirmed stable game and scene asset IDs across
  fixtures, the same save version, CRC and card directory, and a successful
  old-to-new saved-scene restore. No additions to world arenas, fixed pools or
  PAK capacity. The PAK buffer stays 9 MiB. The new IDs cost 10 bytes per
  entity and two descriptors add 16 bytes per scene before alignment. The
  fixed PAK header adds 16 bytes. Existing sector padding absorbs the growth
  for both fixture scenes. File length is 69,632 and resident length is 34,816
  for both versions. The cooker accounts for larger resident data before
  applying the resident-plus-largest-group limit.
  [save.c:72](../../../runtime/common/src/save.c#L72),
  [card.c:151](../../../runtime/ps2/ee/card.c#L151),
  [world.c:23](../../../runtime/common/src/world.c#L23)
  and [cook.cpp:1007](../../../tools/asset_cooker/cook.cpp#L1007).
- **Fixture coverage.** Reviewed the new repeat-cook, stream-content change,
  empty scene, invalid lookup, duplicate and zero IDs, count and alignment
  faults and legacy PAK tests. The Python oracle checked 17 asset entries, two
  scene IDs, 31 entity IDs, the full-file FNV value aefe3635c2aae441 and
  module mask 7. I independently ran that oracle and the candidate headless
  test. The old PAK and source fixtures are unchanged.
  [inspect_pak6.py](../../../tests/fixtures/inspect_pak6.py),
  [test_golden.cpp:41](../../../tests/unit/core/test_golden.cpp#L41)
  and [test_headless.cpp:159](../../../tests/unit/test_headless.cpp#L159).

## Local checks

Focused GCC 15.3.0 host builds used the seven candidate common runtime C
files, the original golden script and the candidate headless test. The other
checks used small C harnesses in ignored build/m017. The PS2 loader harness
replaced file-open, audio locking, cache flush and timer services with host
stubs. It compiled the actual candidate loader source for the host.

```powershell
git archive --format=tar --output=build/m017/candidate.tar 1a1deff runtime tests tools/asset_cooker editor
tar -xf build/m017/candidate.tar -C build/m017/candidate
git archive --format=tar --output=build/m017/base.tar 12ad884 runtime/common
tar -xf build/m017/base.tar -C build/m017/base
python build/m017/candidate/tests/fixtures/inspect_pak6.py
git diff --check 12ad884..1a1deff
```

- **Headless passed.** Compiled each common C file and golden.c with
  gcc -std=c11 -O2 -Wall -Wextra, and linked the C objects with g++
  -std=c++17 -O2 -Wall -Wextra and test_headless.cpp. The fixture path
  was set with -include build/m017/fixture.h. Running
  build/m017/headless.exe printed "all checks passed."
- **Version-1 save passed across versions.** Compiled build/m017/save_bridge.c
  with gcc -std=c11 -O2 -Wall -Wextra against pak.c and save.c at each archived
  revision. Then ran build/m017/save-base.exe and build/m017/save-candidate.exe
  in that order. The base wrote slot0a.sav in the hall, scene entry 7, with
  variable 12 set to -781. The candidate restored the hall and that value.
- **Host PS2 loader smoke passed.** Used gcc -std=c11 -O2 -Wall -Wextra and
  -Dread=m017_read for loader.c, then linked build/m017/loader_smoke.c with
  loader.o and pak.o. Ran build/m017/loader-full.exe and the build compiled
  with -DP2E_FEATURE_3D=0, build/m017/loader-without-3d.exe. Both rejected a
  64-byte PAK 5 header as an unsupported version and a 79-byte PAK 6 header
  as truncated. The full profile read 80 + 34,816 bytes at open, found a
  resident ID before group load, then read one 20,480-byte group. A repeat
  group load did no reads. The profile without 3D refused the intact fixture.
- **Module mask checks reproduced finding 2.** Compiled
  build/m017/module_validation.c with gcc -std=c11 -O2 -Wall -Wextra and the
  candidate pak.o. Running build/m017/module-validation.exe confirmed the
  required syntax errors and the understated-mask behavior.
- **Orchestration check remains coordinator-owned.** node
  tools/orchestration/check.mjs reported the review branch and worktree
  missing from WORKERS.md. No shared records were edited.

No engine source edits. No new cooker build, full suite, editor, PS2Build,
PCSX2 or hardware run was performed for this review. The coordinator owns
findings disposition and the editor, PS2Build and emulator integration checks.
