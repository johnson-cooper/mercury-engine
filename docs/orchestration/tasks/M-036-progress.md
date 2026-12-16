# M-036 report: RPG vertical slice

Complete. Worker claude-sonnet-5-5 (effort high), branch `johnson-cooper/mercury-rpg`, base
`18b0729`. Code at `5073311`, docs at `2ca7bdf`. Nothing pushed.

## What there is

- `rpg` template, *The Quiet Bell*: title (New Game with the choice of rules, Continue), village,
  vault, ending; two people, one with a choice; a four-stage quest in a journal; two weapons, two
  armors, a tonic and the quest item; two chests; crabs, moths and the Mire King; real-time and
  turn-based combat; a fall returns to the village with full health; save from the bag.
- `tools/asset_cooker/rpg.cpp` generates the art, sounds and scenes. Script and game data are in
  `samples/rpg/` and are embedded by `CMakeLists.txt`.
- `p2cook new <folder> <name> rpg`, and "Role-playing game (sample)" in the editor's dialog.

**Added call** (`p2e/game.h`): `int p2e_item_held(const P2eWorld *, uint32_t index, uint32_t *name)`,
the nth held item in `{n1}`..`{n8}` order, so a bag row can act on what it shows. No PAK or save
format change. `docs/INTERFACE_CONTRACTS.md` (C13) is not edited.

## How it was checked

| Check | Result |
|---|---|
| `cmake --build build --config Release --clean-first` | 0 warnings, 0 errors (`build/m036-release.log`) |
| `ctest --test-dir build -C Release` | 30/30 |
| ASan: `-S . -B build/asan -DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF`, CTest | 27/27, no ASan report |
| `node tests/emulator/rpg.mjs build/Release/p2cook.exe` | pass, PS2Build without warnings |

The ASan build prints 82 MSVC warnings, all C5072 and LNK4302 about the ASan configuration.
Running its tests needs the compiler's `bin/Hostx64/x64` folder on `PATH`.

`core.rpg` finishes the game under each rule set, with a save, a reload and one defeat, then
checks Continue with an empty card, the held-item order, the tonic maximum and a chest staying
shut while the bag is full. PCSX2 printed the same two lines, with a memory card save and load:

```
rules=1 stage=255 hp=15 atk=7 def=3 items=111150 weapon=2 armor=4 chests=3 beaten=1f choice=1 falls=1 saved=1 restored=1 fled=0 steps=3191 input=97e99a60
rules=2 stage=255 hp=17 atk=7 def=3 items=110120 weapon=2 armor=4 chests=3 beaten=1f choice=2 falls=1 saved=1 restored=1 fled=1 steps=3333 input=97cbe320
```

The replay steers from the world's state, so the matching `input=` hash and step count are what
show that both got the same buttons. The `rpg` line is in `tests/emulator/suite.ps1`; the suite
as a whole was not run.

## Frame cost (PCSX2, microseconds, 16,667 a frame)

| Frames | Count | Late | Work average / worst | Update average / worst |
|---|---|---|---|---|
| All but card access | 6890 | 0 | 679 / 2637 | 268 / 656 |
| Combat | 2103 | 0 | 775 / 2631 | 314 / 656 |
| Menu open | 691 | 0 | 818 / 2489 | 296 / 614 |
| Memory card save | 2 | 2 | 362,823 / 547,864 | 362,277 / 547,324 |

The card write stalls the game, as `docs/GAMEPLAY.md` already says. These are emulator figures.
Hardware validation is pending.

## Screenshots (looked at, in this worktree, not in git)

- PCSX2: `build/rpg-emu-mmi88g/ps2-{title,village,talk,combat,bag,battle,ending}.png`
  (`bag` and the run's log are from this last run; the others were looked at on the run before,
  which differs only in the messages the bag takes down)
- Desktop preview: `build/rpg-shots/desktop-{title,village,vault,ending}.png`, and the editor's
  scene view `build/rpg-shots/editor-village.png`

The first PCSX2 bag picture had a loot message drawn across the item list; opening the bag now
takes those messages down.

## Not done

- The editor's New Project dialog was not clicked through. `createRpgProject` is covered by
  `p2cook new` and the compiler test.
- Talk, bag and battle were looked at on PCSX2 only: the editor's screenshot mode takes no input.
- `README.md`'s template list and the website do not mention `rpg` (outside this task's files).
