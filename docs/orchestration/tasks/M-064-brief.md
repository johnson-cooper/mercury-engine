# M-064 Save positions, script state and spawned entities (save schema 3)

The user asked why `p2e_request_save` does not store positions, script state and spawned entities
("derive them from variables in `start`"), and to allow it if possible. Read `AGENTS.md`,
`docs/orchestration/HANDOFF.md`, contract C6 and C13 in `docs/INTERFACE_CONTRACTS.md`,
`runtime/common/include/p2e/save.h`, `game.h` (`P2E_SCRIPT_STATE_BYTES`, the 64-byte per-script state
union), `runtime/common/src/` save, world and gameplay code, `docs/GAMEPLAY.md` "Saving", the lantern
sample, the PS2 memory-card save driver and its preflight, `docs/orchestration/DECISIONS.md` entries on
saves (C6, the handle counter D-0xx), `KNOWN_ISSUES.md`.

## Why it is not saved today (put this, corrected by what you find in the code, in the docs)

The save is capped at 2,048 bytes (`P2E_SAVE_MAX_BYTES`), written twice per slot to a memory card whose
writes stall the game; scripts hold up to 64 bytes of state each (up to 256 scripted entities, 16 KB),
entity handles are not stable, and a script's state layout can change when a project is re-cooked, so a
blind dump could restore garbage after an update. Positions and spawned entities were therefore left to
`start` code, a bounded, always-valid approach.

## Design to implement, opt-in and bounded (propose changes in the progress file if the code says otherwise)

Save schema 3 (new contract C26, record it in the progress file as a proposal; the coordinator will
merge it into `docs/INTERFACE_CONTRACTS.md`; do not edit the contracts file yourself). New record types
after the existing records, reader accepts schema 1 and 2 saves unchanged and a schema-3 save written
by a project without the new records loads as before:

1. **Entity snapshot**: an entity or prefab marked "Saved" in the editor (new flag, default off) has its
   position, yaw (and velocity if the entity has a mover), health and active/enabled flag saved, keyed by
   scene asset ID plus authored entity ID. Bounded count (e.g. 64) with a clear failure: if more are marked
   the cooker/editor budget panel reports it and `p2e_request_save` returns an explicit error event.
2. **Script state**: a scripted entity marked "Saved state" has its 64-byte script state saved and
   restored after `start` runs for that entity (so `start` initialises, then the saved state overrides),
   keyed like (1). Bounded count; the layout is guarded by a script-state version number the script (or
   the cook) provides so a changed layout is rejected, not restored.
3. **Spawned entities**: entities spawned at run time from a prefab/type are saved as (prefab or type id,
   position, yaw, state) in a bounded list (e.g. 32), and re-spawned on load before `start`. Handles are
   still not saved; say in the docs that a handle kept in a saved variable is invalid after a load.
4. Total save size cap raised only as far as needed (state the new cap, the card cluster cost and the
   preflight change; the known item "preflight asks for 6 free clusters" can be fixed here if it is in
   the same code). Two-copy alternating writes, readback verification and the newer-version-survives rule
   stay. Everything is allocated statically; every capacity has a failure path.
5. Editor: the Inspector gets "Saved" and "Saved state" toggles and the PS2 Budget panel reports the
   save size (worst case) against the cap. The cooker writes the flags into the PAK (PAK version bump
   and a migration test if the section layout changes; keep the version change minimal).
6. Samples: the lantern sample or another small sample demonstrates a saved position and a saved script
   state without the `start` derivation, and a test proves a load restores it.

## Acceptance

- Unit/CTest cases: round trip of each record type; schema 1 and 2 saves load; a save with unknown/corrupt
  or inconsistent records is rejected; over-capacity and mismatched script-state version give the explicit
  failure; determinism; mixed copies and interrupted write keep the previous save; ASan clean.
- PCSX2 targeted check (not the full suite): the save sample on the PS2 saves to the memory card, the
  emulator is restarted, the game loads and the saved entities are back (use the existing save checks in
  `tests/emulator` as the model; note the output folder). Report the measured card-write time and save size.
  Emulator results are not hardware results; state that.
- Docs updated: GAMEPLAY "Saving" (what is and is not saved, how to mark things, limits, the handle rule),
  TUTORIALS if a save walkthrough exists, KNOWN_ISSUES, CHANGELOG "Unreleased", website pages that repeat
  the old rule (search for "derive them from variables"). Do not touch `website/` structure that M-063 is
  rewriting beyond fixing that statement; the coordinator will reconcile.
- MSVC Release without warnings, full CTest, ASan on the save/world tests.

Rules: ownership `runtime/common` (save, world, gameplay), `runtime/ps2` save driver parts,
`tools/asset_cooker`, `editor/app` (inspector, budget), `samples`, `tests`, the docs above. Do not edit
the shared records or `docs/INTERFACE_CONTRACTS.md`. Keep `tasks/M-064-progress.md` in your branch,
committed each step; it ends as your report with the proposed C26 text, exact commands and results and
what is not proven. Use only this worktree's private PCSX2 instance (`node tools/emulator/pcsx2-instance.mjs`),
never port 21512 or 28011, never kill PCSX2 by name; keep EthEnable false in the private ini. Build with
`--parallel 2`. Stop and report if free disk on `E:` falls below 4 GB.
