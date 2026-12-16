# M-032 progress

Done: C11 health, damage, hitscan and aim in `runtime/common`; host tests in
`tests/unit/core/test_collision.cpp`; shared scene in `tests/unit/core/combat/`;
`tests/emulator/combat.mjs` and `combat.c`, added to `suite.ps1`. MSVC Release and CTest 28/28.
Next: ASan, PCSX2 run and timing, EE size, `docs/GAMEPLAY.md`, report.
Check: `ctest --test-dir build -C Release`; `node tests/emulator/combat.mjs build/Release/p2cook.exe`.
