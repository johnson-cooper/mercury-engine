# M-029 menus navigated by pad focus

Read AGENTS.md, contract C10 and C9 in `docs/INTERFACE_CONTRACTS.md`, `p2e/game.h`, the
"Menus" tutorial and `samples/gameplay/scripts/lantern.c`. Start from the integration commit
named at dispatch.

Implement C10 as written. No PAK format change.

## Acceptance

- `p2e_menu_update` and `p2e_focused` in the shared runtime, with the bounds and order C10 gives.
- Host tests: first focus, each direction, wrap, ties, disabled and newly enabled items, more
  than the item bound, activation event and return value, scene change, identical traces from
  identical inputs, and the highlight colour in the draw list for bitmap and cooked text.
- Lantern Keeper's title screen uses it (new game and continue as two items), and
  `tests/emulator/gameplay.mjs` drives it and passes. A picture check shows the highlighted item
  the same in the editor's Game view and on PCSX2 (extend `tests/emulator/compare.mjs` or say why
  not).
- The tutorial's menu example and `docs/GAMEPLAY.md` describe it.
- MSVC without warnings, full CTest, ASan, PS2Build link without warnings; state the EE size and
  per-world bytes added.

## Ownership

`runtime/common/**`, `samples/gameplay/**`, the template that creates it in `tools/asset_cooker/`,
`tests/unit/core/**`, `tests/emulator/gameplay.mjs`, `tests/emulator/compare.mjs`,
`docs/TUTORIALS.md`, `docs/GAMEPLAY.md` and `tasks/M-029-progress.md`. Use only this worktree's
private PCSX2 instance.
