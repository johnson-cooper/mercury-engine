# M-047 racing slice: progress

## Done
- Template "Racing" (Sunspur Circuit): `tools/asset_cooker/racing.cpp`,
  `samples/racing/scripts/racing.c`, editor New Project, `p2cook new <dir> <name> racing`,
  `p2cook racetrack <project.p2proj>` after editing `data/track.txt`.
- Host test `core.racing` (`tests/unit/racing/`), passing.
- Editor Scene, budget and Play pictures looked at.

## Next
- `tests/emulator/racing.mjs` + `racing.c`, added to `suite.ps1`; look at the pictures.
- MSVC Release without warnings, CTest, ASan.
- Docs: tutorial, GAMEPLAY, TESTING, MEMORY_BUDGETS, BENCHMARKS.

## Check
`cmake --build build --config Release`, then `ctest --test-dir build -C Release -R racing`.
