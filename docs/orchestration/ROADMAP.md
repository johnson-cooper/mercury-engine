# Mercury roadmap: general-purpose engine

Specification: [`MERCURY_ENGINE_MASTER_PROMPT.md`](../MERCURY_ENGINE_MASTER_PROMPT.md).
Baseline: release 0.1.0 (the milestones in [ROADMAP.md](ROADMAP.md)).
Audits behind this plan: [architecture](research/mercury-audit-architecture.md),
[PS2 and networking](research/mercury-audit-ps2.md). Task status is in
[AGENT_COORDINATION.md](AGENT_COORDINATION.md).

Status words: planned, implemented, host-tested, emulator-tested, hardware-tested, blocked.

## What the audits changed

- The runtime assumes **one player, one input and one camera per world**, has no stable entity
  identity and no state capture. Multiplayer needs that changed first.
- The cooked header has **no spare field**, and every blob shares one version. New per-project
  data goes into a single PAK 6 change, not several.
- Older editors **silently drop** unknown project keys and scene components, so new ones need a
  version raise.
- Unused PS2 modules and pools are linked and reserved unconditionally.
- Telemetry leaves out save and report frames and mixes GPU waits: no console performance gate
  can rest on it yet.
- PS2 Ethernet looks feasible through EE lwIP on a reset boot, with estimated costs of 512 KiB
  EE and 320 KiB IOP. Nothing about it has been run. Its sends allocate and parts of the SDK spin.
- Raycasts scan the ray's whole bounding box; hitscan and AI sight need that fixed first.
- Start skinning on the CPU: the VU1 data layout has almost no free space.

## Task graph

```
M-001 contracts, plan (Claude)
 ├─ M-002 PS2 frame series + diagnostic ELF (Codex) ──┬─ M-006 packet codec + loopback (Codex)
 │                                                    └─ M-013 EE lwIP prototype (Codex) ── HW
 └─ M-003 regression fixtures, test split (Claude worker)
      └─ M-004 feature manifest, host side (Claude) ── M-005 PS2 honours features (Codex)
           └─ M-007 PAK 6: module mask, content hash, stable entity IDs (Claude)
                ├─ M-008 split world.c, no behaviour change
                │    └─ M-009 several actors, input commands, tick ── M-012 headless server
                ├─ M-010 query API: DDA ray, sweeps, layers
                ├─ M-011 save schema 2 with migration
                └─ M-014 UI: glyph atlas, menus
```

M-012 also needs M-006. M-013 needs a console with a network adapter before it can be called
working.

## Phases

| Phase | Content | State |
|---|---|---|
| P0 | Audits, baseline, instrumentation, diagnostics, fixtures, contracts, feature manifest | Done for M-001 to M-005; console measurements pending |
| P1 | Input actions, stable entities, queries, UI, save schema, gameplay modules; transport, codec, server skeleton; early LAN | Planned (M-006 to M-014) |
| P2 | Materials and animation, navigation and AI, audio, streaming; RPG and FPS slices; arena replication | Planned |
| P3 | Vehicles and tracks, racing slice; authoritative deathmatch and co-op; impairment tests | Planned |
| P4 | Authoring tools, lobby and server export, streaming refinement, hardware matrix, network racing | Planned |
| P5 | Remaining genre templates, split screen, advanced streaming, research | Planned |

## Contracts still to settle

| ID | Decision | Needed by |
|---|---|---|
| C1 | PAK 6 layout | M-007 |
| C3 | Simulation boundary: actors, per-tick input commands, replicated state, script API version | M-009 |
| C4 | Query API | M-010 |
| C5 | Input action model | M-009 |
| C6 | Save schema 2 | M-011 |
| C8 | Wire conventions (`docs/NETWORK_PROTOCOL.md`) | M-006 |

The feature manifest, frame series, diagnostic lines and source layout are settled in
[INTERFACE_CONTRACTS.md](INTERFACE_CONTRACTS.md).

## Gates that need a person

- **Console:** run the hardware package and later `P2EDIAG`; only that makes anything
  hardware-tested. Networking also needs an Ethernet adapter or a model with a port.
- **Owner approval:** pushing, releasing, license changes, destructive migrations, major scope
  changes.

## Shared resources

- **Emulator:** each worktree uses only its own private instance
  ([EMULATOR_INSTANCES.md](EMULATOR_INSTANCES.md)). Timing-sensitive runs happen with no other
  build or emulator of ours running.
- **PS2Build SDK:** no install or update without the owner's approval.
- **Disk:** `C:` on the build machine has run out before. Builds set `TEMP` and `TMP` to a
  folder inside their worktree.
