# M-037 progress: skeletal animation, CPU reference

## Done
- Runtime (C15): PAK/blob 10, skin asset and scene section, loader checks, pose, blend,
  playback, CPU skinning, script API, `skinning` feature.
- Cooker: glTF skin import, limits and refusals.
- PS2 draw path: replaced position/normal streams from a fixed EE pool (not yet built).
- Editor: Skin component, Play animates, scene view shows the bind pose.
- Host tests (`core.skinning`); format-10 golden and dialogue PAKs. CTest 32/32, MSVC
  Release without warnings.

## Next
1. PS2Build: ELF sizes with the feature off and on; behaviour fixtures with the PS2 toolchain.
2. PCSX2 check in `tests/emulator/`, added to `suite.ps1`.
3. ASan build; docs (GAMEPLAY, TUTORIALS, MEMORY_BUDGETS, BENCHMARKS); editor screenshot.

## Check
    cmake --build build --config Release
    ctest --test-dir build -C Release
