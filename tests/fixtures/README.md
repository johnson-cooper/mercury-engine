# Golden fixtures

`golden/` is what a later PAK or project format must still handle. Treat it as frozen.

| Path | What it is |
|---|---|
| `golden/project/` | A format-2 project with format-1 scenes and a prefab: a 2D yard that leads to a first-person hall and back. Every component type appears. |
| `golden/GAME.PAK` | That project cooked to PAK format 5. |
| `golden/GAME6.PAK` | The same project cooked to PAK format 6, with module mask 7 and content hash `aefe3635c2aae441`. |
| `golden/GAME7.PAK` | The same project cooked to PAK format 7, with module mask 7 and content hash `16ba096bae050575`. |
| `golden/GAME8.PAK` | The same project cooked to PAK format 8, with module mask 7 and content hash `1213ef48215914a0`. |
| `golden/GAME9.PAK` | The same project cooked to PAK format 9, with module mask 7 and content hash `e66d7754d735a814`. |
| `golden/GAME10.PAK` | The same project cooked to PAK format 10, with module mask 7 and content hash `e2b4d9a6446079e8`. |
| `golden/GAME11.PAK` | The same project cooked to PAK format 11, with module mask 7 and content hash `ec0a0a68591195f5`. |
| `golden/GAME12.PAK` | The same project cooked to PAK format 12, with module mask 7 and content hash `996a4179a7e0e473`. |
| `golden/GAME13.PAK` | The same project cooked to PAK format 13, with module mask 7 and content hash `0ac0d151c2f405f3`. |
| `golden/GAME14.PAK` | The same project cooked to PAK format 14, with module mask 7 and content hash `165776b9945e3ce4`. |
| `dialogue/` | The C13 test project, its replay, the expected result line and its format-14 PAK (`core.gameplay` compares a fresh cook byte for byte). |
| `skin/` | `generate.mjs` writes the skinned test character (32 joints; idle, walk and wave clips); `character.gltf` is its 1008-vertex output. |

All art, sound and models are original: `make_golden.py` draws and synthesises them (Python
standard library only). The rest is built-in assets. Nothing third-party or from a game.

The project was written once by `python tests/fixtures/make_golden.py` (it refuses to
overwrite one) and the PAK cooked once with the historical PAK 5 version of `p2cook`:

    p2cook cook tests/fixtures/golden/project/project.p2proj tests/fixtures/golden/GAME.PAK

The PAK 6 fixture was cooked with the MSVC Release `p2cook` from `d6dc08a` on a
copy of that project. Run `python tests/fixtures/inspect_pak6.py` for an independent
little-endian check of the header, content hash, asset table, scene sections and
source entity IDs. The two scene blobs grew by 154 and 196 bytes. The new header
and scene data fit within the previous sector padding, so both files are 69,632
bytes with 34,816 resident.

PAK 7 was cooked with MSVC Release `p2cook` for M-014 using the same project, and
PAK 8 for M-033. `python tests/fixtures/inspect_pak7.py` independently checks the
PAK 7 header and legacy draw entries; `python tests/fixtures/inspect_pak8.py` checks
that PAK 8 holds what PAK 7 did, apart from the version and an empty navigation
section (the project does not ask for a grid). PAK 9 was cooked for M-035;
`python tests/fixtures/inspect_pak9.py` checks that it differs from PAK 8 only in the
version, since the project has no game data. PAK 10 was cooked for M-037;
`python tests/fixtures/inspect_pak10.py` checks that it differs from PAK 9 only in the
version and an empty skin section. PAK 11 was cooked for M-040;
`python tests/fixtures/inspect_pak11.py` checks that it differs from PAK 10 only in the
version and two empty sections, for animation events and sockets. PAK 12 was cooked for
M-044; `python tests/fixtures/inspect_pak12.py` checks that it differs from PAK 11 only in
the version, an empty sector section and the resident-sectors header word. PAK 13 was
cooked for M-045; `python tests/fixtures/inspect_pak13.py` checks that it differs from
PAK 12 only in the version and two empty sections, for particle emitters and the sky.
PAK 14 was cooked for M-046; `python tests/fixtures/inspect_pak14.py` checks that it differs
from PAK 13 only in the version, three empty sections (vehicles, track points and chase
cameras) and a lap count of zero.
`core.golden` checks that the project loads, loses nothing on save and cooks to the PAK 14
asset table and scene sections. `headless` checks that the runtime refuses PAKs 5 to 13
with `P2E_ERR_VERSION`, loads PAK 14 and plays both scenes.

`fonts/Roboto-Medium.ttf` is used by `core.text` to cook a proportional atlas.
See [third-party notices](../../THIRD_PARTY_NOTICES.md) for attribution.

For the CLI export check, build the golden project's ELF with PS2Build and run
`python tests/fixtures/check_export_elf.py <p2cook> <game.elf>` from the repository
root. It verifies the linked marker and checks folder and ISO export with the
original ELF and incompatible copies.

## When a format is bumped

- Do not rewrite `golden/project/`: showing that the new code reads it is the point.
- A PAK bump makes this PAK unreadable by design (PAKs are recooked, not migrated). Keep it,
  assert it is refused with `P2E_ERR_VERSION`, and add a PAK of the new format beside it for
  the headless test.
- A project bump must load this format-2 project; add a new golden project for the new one.
