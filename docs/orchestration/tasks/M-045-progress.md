# M-045 Particles, sky and decals: progress

Base `840f90c`, branch `johnson-cooper/mercury-effects`. Contract C21. Model
claude-sonnet-5-5, effort high.

## Done

- `52f0a07` particles: runtime (`runtime/common/src/particles.c`, both draw paths), PAK 13,
  cooker, budget report, editor component and views, host tests, PAK 13 fixtures.
- `e0dae73` sky: cooker sphere, common draw, PS2 and GL state, scene setting, editor UI.
- `37008e2` decals: built-in Quad, `p2e_place_on_surface`.
- `e5420f8` PCSX2 check `tests/emulator/effects.mjs`, in `suite.ps1`; `particles` off in
  `features.mjs`.
- `8757acc` docs: GAMEPLAY, ASSET_PIPELINE, TUTORIALS, TESTING, MEMORY_BUDGETS, BENCHMARKS.

## Next

ASan, then the full emulator suite, then the final report.

## Uncommitted

Nothing but what is being worked on.
