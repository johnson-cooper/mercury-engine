# M-036 RPG vertical slice

Read AGENTS.md, section 12 of `MERCURY_ENGINE_MASTER_PROMPT.md`, contracts C10, C11 and C13 in
`docs/INTERFACE_CONTRACTS.md`, `p2e/game.h`, `docs/GAMEPLAY.md`,
`tools/asset_cooker/gameplay.cpp` and `arena.cpp` (how a template ships art, scenes and scripts),
`samples/gameplay/scripts/lantern.c`, `tests/fixtures/dialogue/`, `tests/unit/arena/` and
`tests/emulator/{arena,dialogue}.mjs` (one input replay shared by host and PS2). Start from the
integration commit named at dispatch.

Make a small, original role-playing game as a new project template, `rpg`.

## The game

- A title screen with New Game and Continue, a town and a dungeon (top-down 2D), and an ending.
  Generated art and sounds only, with an original setting and names.
- At least two people to talk to, one with a choice that matters, and one quest with several
  stages shown in a journal.
- Items: at least a weapon, armor and a consumable. Equipment changes combat numbers. Loot comes
  from a chest and from a defeated enemy. An inventory screen equips and uses items.
- Combat with health, at least two enemy kinds and one stronger last enemy. The rules are
  selectable at New Game: **real time** (move, strike, enemies approach and hit) or **turn based**
  (an encounter opens a menu: attack, item, flee). Both use the same stats and items, and both
  can finish the game. The choice is saved.
- Losing has a defined result (back to town or the title), never a stuck state.
- Save from the game and Continue restores scene, quest, items, equipment, health and defeated
  enemies or opened chests.

## Shape

- Data (items, quests, dialogue) in the template's `data/game.p2data`; scripts in
  `samples/rpg/scripts/`, copied into the project by the template. `p2cook new <folder> <name>
  rpg` and the editor's new-project dialog create it.
- Use the existing calls. If one is missing, add the smallest additive call to `p2e/game.h` and
  name it in your report. Do not change PAK or save formats; stop and ask if you cannot do
  without. 64 variables and the C13 limits are all the persistent state there is.
- Every pool and table is bounded, with a defined result when it is full.

## Acceptance

- A host test finishes the game from injected input once under each rule set, including a save,
  a reload and one defeat.
- The private PCSX2 run of the same input prints the same result lines, with a memory card save
  and load. Add it to `tests/emulator/suite.ps1`.
- Frame cost recorded on PCSX2 (update and total work, average and worst, late frames) in combat
  and with a menu open. The target is 60 frames a second with no late frames.
- Screenshots from the desktop preview and from PCSX2 that you have looked at; keep them under
  `build/` and name them in your report.
- MSVC Release without warnings, full CTest, ASan, PS2Build link of the template without
  warnings.
- `docs/TUTORIALS.md` gains a short section on starting from the template.

## Ownership

`samples/rpg/**`, `tools/asset_cooker/**`, the template entry in `editor/app/`, the script
embedding in `CMakeLists.txt`, additive changes in `runtime/common/**`, `tests/unit/**` and
`tests/fixtures/**` for this game and the compiler test, your emulator test and one line in
`suite.ps1`, `docs/GAMEPLAY.md`, `docs/TUTORIALS.md`, and `tasks/M-036-progress.md`.

## Running things

Use only this worktree's private PCSX2 instance. Run only the emulator checks your change can
affect. Commit progress in steps as AGENTS.md says.
