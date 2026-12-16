# M-035 Dialogue, inventory and quest state

Read AGENTS.md, contracts C13, C6, C9 and C10 in `docs/INTERFACE_CONTRACTS.md`, `p2e/game.h`,
`runtime/common/src/{save.c,render.c,pak.c,gameplay.c}`, how M-033 added a cooked section and a
format version, `editor/app/`, and `tests/unit/arena/` with `tests/emulator/arena.mjs` (the shared
input replay used by host and PS2). Start from the integration commit named at dispatch.

Implement C13. No game template: M-036 builds the RPG slice on this.

## Acceptance

- Cooker and loader tests: every limit, duplicates, dangling references, bad UTF-8, and damaged
  data entries rejected (extend the PAK mutation tests). Projects without game data cook as before
  apart from the version. Golden fixtures for the new version are added; earlier ones stay.
- Runtime tests: give and take at the bounds, equip, quest stages, conditions and effects, choice
  filtering, the string tokens including wrapping of a cooked font, scene change keeps state.
- Save tests: round trip, version-1 and current schema-2 saves load, a save that names removed
  data, the 2048-byte worst case, and the existing corruption and interruption cases still pass.
- A small test scene: talk to someone, accept a quest, receive an item, finish the quest, save,
  restart and load. Host and private PCSX2 print the same result line from the same injected input
  (`tests/emulator/dialogue.{c,mjs}`), including a memory card save and load. Add it to
  `tests/emulator/suite.ps1`.
- The editor window works on a real project: show it in a screenshot you have looked at, and test
  its document operations and undo without a window.
- Report EE size added, arena and `P2eGame` bytes, PAK bytes for the test data and the frame cost
  with a dialogue open.
- `docs/GAMEPLAY.md` and `docs/TUTORIALS.md` describe it. MSVC Release without warnings, full
  CTest, ASan, PS2Build link without warnings.

## Ownership

`runtime/common/**`, `runtime/ps2/ee/` only where saves need a larger buffer,
`tools/asset_cooker/**`, `editor/**`, format version references that would otherwise be wrong,
`tests/**` for this feature and one line in `suite.ps1`, `docs/GAMEPLAY.md`, `docs/TUTORIALS.md`,
and `tasks/M-035-progress.md`. Stop and ask if C13 cannot be met as written.

## Running things

Use only this worktree's private PCSX2 instance. Run only the emulator checks your change can
affect; the coordinator runs the full suite after the merge because the format changes. Commit
progress in steps as AGENTS.md says.
