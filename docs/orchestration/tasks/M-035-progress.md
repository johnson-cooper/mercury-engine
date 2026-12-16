# M-035 dialogue, inventory and quest state: report

Base 6926a24, branch `johnson-cooper/mercury-story`. A Codex worker wrote f4e45fd and 8e3301c and
stopped at its usage limit. A Claude worker reviewed both against C13, fixed them and finished.

## Done

- Cooker: `data/game.p2data` to one resident `P2E_ASSET_DATA` entry; PAK and blob version 9.
- Loader checks, runtime state, the C13 script API, the string tokens and font glyphs.
- Schema 2 record types 2 and 3, whole-save cap 2048 bytes. The PS2 card buffer follows
  `P2E_SAVE_READ_BYTES`, so `runtime/ps2` needed no edit.
- Editor: **File > Game data...**, with undo and redo, and the cooker's complaint beside the record.
- Test project `tests/fixtures/dialogue/`, host tests, `tests/emulator/dialogue.{c,mjs}` (in
  `suite.ps1`), PAK 9 golden files and `tests/fixtures/inspect_pak9.py`.
- `docs/GAMEPLAY.md` and `docs/TUTORIALS.md`.

## Found in the WIP commit and fixed

- The new story tests did not compile (included outside their namespace; lost backslashes and an
  accented letter). Once built, `core.text` and `headless` failed on stale expectations.
- Ctrl+Z, Ctrl+Y, Delete and Ctrl+D acted on the scene while the data window was focused.
- Data with an error could not be saved, which also blocked saving the scene (Ctrl+S).
- Play and the preview read the file on disk, not the unsaved data.
- Kinds, targets and next nodes were typed as raw strings and IDs, and text was lost unless Enter
  was pressed.

## Choices to check

- The preview cooks without game data while it has an error, so the scene stays editable; build and
  export fail with the message.
- Switching scenes does not ask about unsaved game data (it stays open); closing or quitting does.
- A saved quest stage that no longer exists loads as not started. A count above a lowered maximum
  is cut to it.

## Measured

| What | Value |
|---|---|
| EE, default game, against 6926a24 | text +5,664, data +96, bss +1,664 bytes |
| Test scene arena, `P2eGame` | 1,344 and 436 bytes |
| Test PAK | 22,528 bytes; game data entry 952 bytes, font atlas 16,416 |
| Frame submit with a dialogue open (PCSX2, 57 frames) | average 99 µs, worst 102 µs |
| Largest save this runtime writes | 1,868 bytes |

## Checks

On the final code:

- MSVC Release with the editor: no warnings. CTest 29/29.
- ASan (`build/asan`, editor off): 26/26, no warnings beyond C5072 and LNK4302.
- `python tests/fixtures/inspect_pak9.py`: pass.
- PS2Build of the default game and of the dialogue test: no warnings.
- Private PCSX2: `dialogue.mjs` passes, including a memory card save and load, and prints the host
  line `held=1 quest=255 equipped=1 ends=1 value=11 open=0 status=1`. `saves.mjs` passes, and
  `saves.mjs <p2cook> mmce`. The instance is stopped.
- Screenshots of the window on the test project, its dialogue tab, an error beside its record and
  Play with the compiled script (in `build/m035-shot/`, not committed).

Not done: the full emulator suite, hardware, Linux and macOS builds. Typing into the window's
fields was not exercised by any automated check. Game data has no autosave.

## For the coordinator

- `INTERFACE_CONTRACTS.md` still says "planned" for C13, and "Saves" and C6 still say 512 and 513
  bytes. The cap is now 2048 and the read capacity 2049.
- README, CHANGELOG (beyond the PAK 9 wording) and the website do not describe the feature yet.
