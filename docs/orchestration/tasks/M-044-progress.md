# M-044 World sectors: progress

## Done
- Probe on the private PCSX2 instance (slot 16): an EE loader thread above the main thread
  (main lowered to 64, loader 63; the main thread's default priority here is 1) read 4 MiB
  three times from `host:` with blocking `read()`, checksums correct, frame times
  16661..16671 us. Emulator figures. Probe: `runtime/ps2/build/m044-probe/` (ignored by git).
- Baseline, untouched runtime, `staged.yaml`, gcc: `game.elf` 2290128 bytes (.text 312520,
  .data 268612, .rodata 21152, .bss 10792484), 66/66 steps.
- Runtime, portable part: PAK 12 sector records, loader checks, sector group windows, the
  policy (`runtime/common/src/sector.c`), unloaded behaviour, script calls and events.
  `p2e_runtime` builds with MSVC Release without warnings.

- Cooker (Sector component, scene setting, `sectors` feature, grouping, budgets) and editor
  (component, setting, boxes, budget window). Full MSVC Release build without warnings.

- PAK 12 fixtures (`golden/GAME12.PAK`, `dialogue/GAME12.PAK`, `inspect_pak12.py`).
- `core.sectors` (`tests/unit/core/test_sectors.cpp`): grouping, budgets, cooker rules,
  loader checks and fuzzing, policy, unloaded behaviour, platform calls, save. CTest 35/35
  (MSVC Release).

## Next
- PS2 runtime: loader thread, slots, GS regions, telemetry.
- PCSX2 check in `tests/emulator/suite.ps1`, ASan, docs, full suite.

## Uncommitted
Nothing after each commit of this file.

## How to check
`cmake --build build --config Release`, `ctest --test-dir build -C Release`.
