# M-011 save migration

Clean base `352d0e7b993348683a32d10f798b54a20b64ee1a`, branch
`johnson-cooper/mercury-save-v2`. At dispatch `git status -sb` was clean.
`node tools/orchestration/check.mjs` flagged only this newly dispatched
branch and worktree missing from WORKERS.md. Shared records belong to the coordinator.

## Baseline

Both focused tests passed on MSVC 19.44.35228. The Crystal Run 2 fixture
linked with PS2Build GCC. Its compilation database validated (42 entries).
EE size was 296156 text, 268316 data and 10394340 BSS, in bytes.
The card buffer symbol was 288 bytes. No runtime sources changed yet.
Next implement C6 and cover import, recovery, bounds and readback faults.
All build outputs are ignored under `build/`.

Run in Windows PowerShell from the task root. The dependency sources are read-only.
Run the build and test lines again after changes.

```powershell
$env:TEMP = $env:TMP = "$PWD\build\tmp"
$cm = "C:\Program Files\CMake\bin\cmake.exe"
$ct = "C:\Program Files\CMake\bin\ctest.exe"
New-Item -ItemType Directory -Force $env:TEMP | Out-Null
$deps = (Resolve-Path ../ps2game-engine/build/_deps).Path.Replace('\','/')
& $cm -S . -B build -DP2E_BUILD_EDITOR=OFF "-DFETCHCONTENT_SOURCE_DIR_JSON=$deps/json-src" "-DFETCHCONTENT_SOURCE_DIR_STB=$deps/stb-src" "-DFETCHCONTENT_SOURCE_DIR_CGLTF=$deps/cgltf-src"
if ($LASTEXITCODE) { throw "Configure failed" }
& $cm --build build --config Release --target p2e_tests --parallel 1
if ($LASTEXITCODE) { throw "Build failed" }
& $ct --test-dir build -C Release -R '^core\.(gameplay|sample)$' --output-on-failure
```

PS2Build generates the build manifest, then its bundled Ninja runs serially.
Use `$tag='before'` on the base and `$tag='after'` on the candidate.
Stack usage files are GCC static frame counts, not measured stack high water.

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
