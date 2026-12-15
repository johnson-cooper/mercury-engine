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
