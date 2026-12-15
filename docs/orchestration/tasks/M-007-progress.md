# M-007 PAK 6 worker progress

Base `12ad884b30bd4052299a4a00acfe9210948dd618` on `johnson-cooper/mercury-pak6`
was clean (`git status --short --branch`, `git rev-parse HEAD`). At dispatch
`node tools/orchestration/check.mjs` reported only this new branch and worktree
missing from WORKERS.md, a coordinator record.

The frozen PAK 5 measures 69,632 bytes, 34,816 resident (file length and LE32
at byte 28). Plan to implement C1 with bounded lookups, preserve dense order and
streaming, then run focused MSVC tests and inspect the new fixture independently.

## Implementation

Following coordinator clarification (C1 in `8c4a1e1`), retained the 48-byte
P2eEntity and its replay assertion. Added two resident sections to the contiguous
scene table, moving its tail by 16 bytes. The existing cooker ID map supplies
the sorted permutation. Added PAK 6 metadata, version and section validation,
ID lookup, and PS2 profile gating. No schema or editor changes.

In PowerShell with `$env:TEMP = $env:TMP = "$PWD\build\tmp"` (created first),
using CMake and CTest from `C:\Program Files\CMake\bin`:

```powershell
cmake -S . -B build -DP2E_BUILD_EDITOR=OFF
cmake --build build --config Release --parallel 1 --target p2cook
Copy-Item tests/fixtures/golden/project -Destination build/golden -Recurse
build/Release/p2cook.exe cook build/golden/project.p2proj build/GAME6.PAK
```

MSVC 19.44, Visual Studio 17 2022. All passed, no build warnings, trial PAK
69,632 bytes in ignored build/. Next inspect it independently and commit the
new oracle and tests. No tracked work left uncommitted at this checkpoint.

## Worker report

Baseline log `48c6f12`, runtime and cooker `d6dc08a`, tests and fixture in this
report's commit. The implementation changes format.h, runtime.h, pak.c, loader.c
and cook.cpp. The tests cover the original header prefix and exact PAK 5
rejection, structural corruption, profile masks, 64-bit ID round trips and
reordering, lookup before group load, repeated cooking and changing just the
streamed music payload. The frozen project and GAME.PAK are unchanged.

```powershell
Copy-Item build/GAME6.PAK tests/fixtures/golden/GAME6.PAK
python tests/fixtures/inspect_pak6.py
cmake --build build --config Release --parallel 1 --target p2e_tests p2e_headless_tests
ctest --test-dir build -C Release --output-on-failure -R '^core\.(document|golden|streaming|replay|roundtrip)$|^headless$'
ctest --test-dir build -C Release --output-on-failure -E '^core\.(document|golden|streaming|replay|roundtrip)$|^headless$'
cmake --build build --config Release --parallel 1 --target p2e_tests
ctest --test-dir build -C Release --output-on-failure -R '^core\.(document|streaming)$'
git diff --check
```

All passed. MSVC Release built without warnings. CTest passed 6/6 (18.37 s)
and 12/12 (38.40 s), then 2/2 (3.63 s) after adding isolated profile tests and
restoring test audio after the stream mutation. Python independently decoded
17 assets and 31 entity IDs, checked the scene IDs and original section counts,
and recomputed FNV-1a-64 `aefe3635c2aae441` over the complete file. Module mask 7.

| Bytes | PAK 5 | PAK 6 | Delta |
|---|---:|---:|---:|
| File | 69632 | 69632 | 0 |
| Resident | 34816 | 34816 | 0 |
| Yard blob | 1776 | 1930 | +154 |
| Hall blob | 2032 | 2228 | +196 |

Existing alignment padding absorbs the growth here. Other projects pay a
16-byte header increase, 16 bytes per scene and 10 per entity before alignment.
No new arena data. As specified, the runtime consumes the stored content hash
without rereading streamed bytes. Script API and ABI code are untouched. The
editor's existing script compatibility key includes P2E_FORMAT_VERSION, so
old compiled scripts need a rebuild.

No pending source edits. Next for coordinator: review the branch from
`12ad884`, run editor and combined PS2Build/PCSX2 validation, and sync the
shared records on integration. The worker's `node tools/orchestration/check.mjs`
reports the fixed base's stale WORKERS.md and code sync marker. Workers cannot
edit them. No editor, PS2Build, emulator, sanitizer or hardware run here.

## M-017 review fixes

Follow-up at `1a1deff` for findings 1 and 2 from `7582786`. The shared PAK
parser rejects understated 2D and 3D requirements using resident scene
descriptors, audio using the resident asset table, and streamed music using the
sound header. It accepts additional declared, known requirements and uses the
stored content hash without reading more from disc.

The loader uses the version and supported module mask in its 12-byte `.p2e_pak`
ELF section for boot checks. The runtime reference keeps the section through
linker garbage collection. `p2cook export` reads the ELF32 little-endian section
table and checks the marker against the cooked PAK before writing any output.
Folder and ISO packaging via the existing `GamePackage` API retain their callers.
README and CLI help describe the prebuilt ELF requirement.

MSVC Release build and focused checks from the worktree root, with `TEMP` and
`TMP` set to `build/tmp` and CMake/CTest from `C:/Program Files/CMake/bin`:

```powershell
cmake --build build --config Release --parallel 1 --target p2cook p2e_tests p2e_headless_tests
ctest --test-dir build -C Release --output-on-failure -R '^core\.(document|golden|streaming|roundtrip)$|^headless$'
python tests/fixtures/inspect_pak6.py
git diff --check
```

All five CTest cases passed. The malformed PAK cases remove individual bits
from valid fixtures, including removal of only the stream bit with audio still
declared and only resident bytes supplied. `core.document` still packages a
dummy ELF through `GamePackage`. The independent oracle confirmed the original
PAK 6 layout and hash `aefe3635c2aae441`.

With the golden project's `golden.c` and the staged build file in `build/m017-ps2`,
the staged loader, parser and format header were checked against the worktree.
Ran `ps2build build -c ps2.yaml -o build/review-fix --toolchain gcc` in that
directory with PS2Build v2026.11.11. All 62 steps passed, with no warnings in
`build/m017-ps2-review-fix.log`. GNU linker garbage collection was enabled.
From the root, `python tests/fixtures/check_export_elf.py build/Release/p2cook.exe
build/m017-ps2/build/review-fix/bin/game.elf` verified the linked PAK 6 marker
with module mask `0xf`. It published both a folder and an ISO, then rejected 14
incompatible or malformed ELF variants for both targets and checked that the
previous ELF, PAK and ISO bytes were preserved.

No pending source edits. The coordinator can now integrate this commit, update
the shared contract and hardware notes, and run the combined checks. No editor,
PCSX2 or console was run for the follow-up. The worker branch's orchestration
check reports the stale integration records, which the coordinator owns.
