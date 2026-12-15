# Golden fixtures

`golden/` is what a later PAK or project format must still handle. Treat it as frozen.

| Path | What it is |
|---|---|
| `golden/project/` | A format-2 project with format-1 scenes and a prefab: a 2D yard that leads to a first-person hall and back. Every component type appears. |
| `golden/GAME.PAK` | That project cooked to PAK format 5. |

All art, sound and models are original: `make_golden.py` draws and synthesises them (Python
standard library only). The rest is built-in assets. Nothing third-party or from a game.

The project was written once by `python tests/fixtures/make_golden.py` (it refuses to
overwrite one) and the PAK cooked once with:

    p2cook cook tests/fixtures/golden/project/project.p2proj tests/fixtures/golden/GAME.PAK

Tests: `core.golden` (the project loads, loses nothing on save, and cooks to the same asset
table and scene sections as the PAK) and `headless` (the runtime alone loads the PAK and plays
both scenes).

## When a format is bumped

- Do not rewrite `golden/project/`: showing that the new code reads it is the point.
- A PAK bump makes this PAK unreadable by design (PAKs are recooked, not migrated). Keep it,
  assert it is refused with `P2E_ERR_VERSION`, and add a PAK of the new format beside it for
  the headless test.
- A project bump must load this format-2 project; add a new golden project for the new one.
