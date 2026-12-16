# M-033 progress: navigation and a simple enemy

Base `8b1d97f`.

## Done

- PAK 8: scene section `P2E_SEC_NAV`, loader checks, cooker flood (`NavProbe`, `navGrid` in
  `cook.cpp`), `navigation` scene setting and editor checkbox.
- Incremental A* and the `p2e_path_*` calls (`gameplay.c`, `p2e/game.h`).
- `GAME8.PAK` and `tests/fixtures/inspect_pak8.py`. MSVC Release without warnings, CTest 28/28.

## Next

- Cooker, loader and search tests; the enemy scene, host and PCSX2; measurements; GAMEPLAY.md.
