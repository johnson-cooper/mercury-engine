# M-011 save migration: report

Branch `johnson-cooper/mercury-save-v2`, clean base `352d0e7b993348683a32d10f798b54a20b64ee1a`.
The Codex worker recorded the baseline and left a WIP (`abbf217`); a Claude worker
(claude-sonnet-5-5) reviewed it against C6, built it, added two test cases and ran the checks
below. State: implementation complete, host tests and PS2Build links pass. **PCSX2 cases not
run** (coordinator's). Retail hardware pending.

## What changed

- `save.h`, `save.c`: C6 envelope written byte by byte, version-1 import, 512-byte cap with a
  513-byte read, whole-file validation before game state changes, sequence compare modulo 2^32
  (A on a tie or an exact half range), full readback comparison.
  `p2e_save_checksum`, `p2e_save_valid`, `P2eSaveFile`, file names and service API are unchanged.
- `card.c`: DMA buffer is 576 bytes (513 rounded to cache lines), writes capped at 512.
- `test_gameplay.cpp`: schema, legacy, mixed-copy, wrap, corruption, truncation, future-version
  and storage-fault cases.
- `recovery.c`, `saves.mjs`: version-2 short write and cold-boot migration, maximum-size and
  trailing-byte cases.

## Choices to accept or change (C6 does not settle them)

- Unknown record types are skipped by length. This runtime writes only variables, so two saves
  drop an unknown record from both copies. A later record that must not be lost needs a new
  version number, or this rule changed now.
- A newer version in either copy: save writes nothing and returns status 6; load uses the other
  valid copy, else reports damaged. The slot cannot be saved to by this runtime until that file
  is deleted. A bit flip that raises the version field has the same effect.
- A read error on either copy: save writes nothing and returns it (the base stopped only for
  no device). A permanently unreadable copy blocks the slot.
- `write` must return 0 or a negative status; a positive value is now status 6.
- Not fixable here: a version-1 runtime sees version-2 files as damaged and can overwrite them.

## Results

MSVC 19.44.35228, Release: `core.gameplay` and `core.sample` passed, no compiler warnings
in the build output. PS2Build GCC: the save fixture (42 compile-database entries, valid) and
the recovery fixture linked with no warnings. `node --check tests/emulator/saves.mjs` passed;
its `expectedSave` bytes match the CRC pinned in the unit test, and its `legacy` buffer equals
the real version-1 card file from R-042.

Save fixture, base to candidate (bytes):

| | Base | Candidate | Added |
|---|---:|---:|---:|
| EE text | 296,156 | 296,892 | 736 |
| EE data | 268,316 | 268,316 | 0 |
| EE BSS | 10,394,340 | 10,394,660 | 320 |
| Card buffer (in BSS) | 288 | 576 | 288 |
| `p2e_save_slot` frame | 1,232 | 896 | -336 |
| `p2e_load_slot` frame | 640 | 864 | 224 |

`read_pair` is 112 in both; the base also called a 304-byte checksum frame, now inlined.
These are GCC static frame sizes, not a measured stack high water. No heap, no IOP change.

## Not run

`saves.mjs` (ROM and `mmce`), `recovery.mjs`, the full CTest suite, the editor build, Linux or
sanitizer builds, hardware. Coordinator, after building `p2cook`:

```powershell
$cook = (Resolve-Path build/Release/p2cook.exe).Path
node tests/emulator/saves.mjs $cook
node tests/emulator/saves.mjs $cook mmce
node tests/emulator/recovery.mjs $cook
```

Shared docs to update on acceptance: `INTERFACE_CONTRACTS.md` (C6 is no longer planned; `read`
must accept a 513-byte capacity) and the save sizes in `MEMORY_BUDGETS.md`.

## Host and PS2Build commands

Run in Windows PowerShell from the task root. The dependency sources are read-only.
All build outputs are ignored.

```powershell
$env:TEMP = $env:TMP = "$PWD\build\tmp"
$cm = "C:\Program Files\CMake\bin\cmake.exe"
$ct = "C:\Program Files\CMake\bin\ctest.exe"
New-Item -ItemType Directory -Force $env:TEMP | Out-Null
$deps = (Resolve-Path ../ps2game-engine/build/_deps).Path.Replace('\','/')
& $cm -S . -B build -DP2E_BUILD_EDITOR=OFF "-DFETCHCONTENT_SOURCE_DIR_JSON=$deps/json-src" "-DFETCHCONTENT_SOURCE_DIR_STB=$deps/stb-src" "-DFETCHCONTENT_SOURCE_DIR_CGLTF=$deps/cgltf-src"
if ($LASTEXITCODE) { throw "Configure failed" }
& $cm --build build --config Release --target p2e_tests p2cook --parallel 1
if ($LASTEXITCODE) { throw "Build failed" }
& $ct --test-dir build -C Release -R '^core\.(gameplay|sample)$' --output-on-failure
```

PS2Build generates the build manifest, then its bundled Ninja runs serially.
Use `$tag='before'` on the base and `$tag='after'` on the candidate.

```powershell
$stage = "build/ps2-$tag"
node --input-type=module -e "import { stageRuntime } from './tests/emulator/stage.mjs'; stageRuntime('$stage','tests/emulator/saves')"
$yaml = (Get-Content -Raw runtime/ps2/staged.yaml).Replace('-std=c99]', '-std=c99, -fstack-usage]')
Set-Content -Encoding ASCII "$stage/ps2.yaml" $yaml
Push-Location $stage
try {
  ps2build generate --toolchain gcc
  if ($LASTEXITCODE) { throw "Generate failed" }
  ps2build validate build/compile_commands.json
  & "$env:LOCALAPPDATA\ps2build\tools\ninja.exe" -f build/build.ninja -j1 | Tee-Object build.log
  if ($LASTEXITCODE) { throw "Build failed" }
} finally { Pop-Location }
$ee = "$env:LOCALAPPDATA\ps2build\toolchain\ee\bin\mips64r5900el-ps2-elf"
& "$ee-size.exe" "build/ps2-$tag/bin/game.elf"
& "$ee-nm.exe" -S "build/ps2-$tag/bin/game.elf" | Select-String ' buffer$'
Get-Content "build/ps2-$tag/obj/game/common/src/save.su"
```

Recovery fixture link (`recovery.mjs` does this itself when an instance is set up):

```powershell
$stage = "build/ps2-recovery"
node --input-type=module -e "import { stageRuntime } from './tests/emulator/stage.mjs'; stageRuntime('$stage')"
Copy-Item tests/emulator/recovery.c, tests/emulator/faults.c "$stage/ps2/ee/"
Set-Content -Encoding ASCII "$stage/ps2/ee/build_id.h" '#define P2E_BUILD_ID "test-recovery"'
$flags = -join ('read','audio_init','SifExecModuleBuffer','mcWrite','p2e_world_update' | ForEach-Object { "`"-Wl,--wrap=$_`", " })
$yaml = (Get-Content -Raw runtime/ps2/staged.yaml).Replace('ldflags: [', "defines: [P2E_GROUP_FAULT]`n    ldflags: [$flags")
Set-Content -Encoding ASCII "$stage/ps2.yaml" $yaml
Push-Location $stage
try { ps2build build --toolchain gcc } finally { Pop-Location }
```
