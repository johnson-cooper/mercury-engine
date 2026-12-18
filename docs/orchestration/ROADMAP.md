# Mercury roadmap: general-purpose engine

Specification: [`MERCURY_ENGINE_MASTER_PROMPT.md`](../../MERCURY_ENGINE_MASTER_PROMPT.md).
Baseline: release 0.1.0 (the milestones in [../ROADMAP.md](../ROADMAP.md)).
Audits behind this plan: [architecture](../research/mercury-audit-architecture.md),
[PS2 and networking](../research/mercury-audit-ps2.md). Task status and acceptance criteria are in
[TASKS.md](TASKS.md).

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

## Specification to milestones

"0.1.0" means the capability existed at the baseline; its tested state is in
[../../DEVELOPMENT_STATUS.md](../../DEVELOPMENT_STATUS.md). "No task" means nothing is planned in
detail yet. Nothing is hardware-tested.

| Spec section | Tasks | State |
|---|---|---|
| 1 Audit and baseline | A-01, A-02, M-001 | Done (R-001) |
| 2 Hardware contract: budgets, instrumentation | 0.1.0, M-002, H-001 | Emulator-tested; console numbers blocked (B-001) |
| 3 Architecture and feature profiles | M-004, M-005, M-007 | Profiles emulator-tested for the modules that exist; stable IDs planned |
| 4 Graphics and animation | 0.1.0; materials: no task | 2D, 3D and skeletal animation emulator-tested; materials not started |
| 5 World and asset pipeline | 0.1.0, M-007 | Scene-group streaming emulator-tested; world streaming: no task |
| 6 Physics and collision | 0.1.0, M-010 | Basic collision host-tested; query API planned; rigid bodies: no task |
| 7 Gameplay framework | 0.1.0, M-009, M-014 | Scripts, events, timers host and emulator-tested; actor, combat, quest, vehicle modules: no task |
| 8 AI and navigation | no task | Planned (P2) |
| 9 UI, audio, persistence, scripting | 0.1.0, M-011, M-014 | Existing audio never heard; UI and save schema planned; audio mixing: no task |
| 10 Multiplayer | M-015, M-006, M-009, M-012, M-013, M-018 | Wire framing agreed, codec and transport in progress |
| 11 Editor and developer experience | 0.1.0, M-004 | Feature window done; further tools: no task |
| 12 Genre templates | no task | Matrix in [../GENRE_SUPPORT.md](../GENRE_SUPPORT.md) |
| 13 Phases | below | P0 done except console measurements |
| 14 Testing and documents | all | See below |

The documents section 14 names, or their equivalents here: this file (roadmap),
[ARCHITECTURE](../ARCHITECTURE.md) (engine architecture), [NETWORK_PROTOCOL](../NETWORK_PROTOCOL.md)
(M-015), [HARDWARE_VALIDATION](../HARDWARE_VALIDATION.md), [GENRE_SUPPORT](../GENRE_SUPPORT.md),
[MEMORY_BUDGETS](../MEMORY_BUDGETS.md) with [BENCHMARKS](../BENCHMARKS.md) (performance budgets),
[DECISIONS](DECISIONS.md), [CHANGELOG](../../CHANGELOG.md), [KNOWN_ISSUES](../../KNOWN_ISSUES.md).

## Task graph

```
M-001 contracts, plan (Claude)
 ├─ M-015 network protocol contract (Codex) ── M-006
 ├─ M-002 PS2 frame series + diagnostic ELF (Codex) ──┬─ M-006 packet codec + loopback (Codex)
 │                                                    └─ M-013 EE lwIP prototype (Codex) ── HW
 └─ M-003 regression fixtures, test split (Claude worker)
      └─ M-004 feature manifest, host side (Claude) ── M-005 PS2 honours features (Codex)
           └─ M-007 PAK 6: module mask, content hash, stable entity IDs (Codex)
                ├─ M-008 split world.c, no behaviour change
                │    └─ M-009 several actors, input commands, tick ── M-012 headless server
                ├─ M-010 query API: DDA ray, sweeps, layers
                ├─ M-011 save schema 2 with migration
                └─ M-014 UI: glyph atlas, menus
```

M-012 also needs M-006, M-018 and M-020. M-013 needs a console with a network adapter before it can be called
working.

## Phases

| Phase | Content | State |
|---|---|---|
| P0 | Audits, baseline, instrumentation, diagnostics, fixtures, contracts, feature manifest | Done for M-001 to M-005; console measurements pending |
| P1 | Input actions, stable entities, queries, UI, save schema, gameplay modules; transport, codec, server skeleton; early LAN | Done on desktop and PCSX2 (R-055). Open: console tests, PS2 networking in the runtime (M-013), prefabs beyond 0.1.0 |
| P2 | Materials and animation, navigation and AI, audio, streaming; RPG and FPS slices; arena replication | Done on desktop and PCSX2 (M-032 to M-045, R-068). Audio not heard; nothing on a console |
| P3 | Vehicles and tracks, racing slice; authoritative deathmatch and co-op; impairment tests | Done on desktop and PCSX2. M-046 and M-047 (racing slice) done (R-069, R-070); M-048 (PS2 client, PCSX2 only) done (R-071); M-049 (prediction, lag compensation, four players) done (R-072); M-050 (co-op role-playing) done (R-073); M-051 (stress and impairment) done (R-074). M-052 (late frame by phase) done (R-075). The worker's full suite on the same code passed 52/52; M-053 and M-054 are follow-ups |
| P4 | Authoring tools, lobby and server export, streaming refinement, hardware matrix, network racing | M-055 (lobby, match lifecycle, server configuration) done (R-076); M-056 network racing done (R-079); M-057 server export and playtest done (R-077); M-058 portability fix done (R-078); editor authoring and streaming tasks to come |
| P5 | Remaining genre templates, split screen, advanced streaming, research | Planned |

## P2 order

M-032 combat and M-033 navigation first: both slices need them and they do not share files. Then
the FPS arena (M-034), which gates arena replication (M-039). The RPG path (M-035, M-036) follows.
Animation (M-037) and audio (M-038) are independent. Materials and world streaming get tasks when
a slice needs them.

## Contracts still to settle

| ID | Decision | Needed by |
|---|---|---|
| C3 | Simulation boundary: actors, per-tick input commands, replicated state, script API version | M-009 |
| C5 | Input action model | M-009 |
| C6 | Save schema 2 | M-011 |

The feature manifest, frame series, diagnostic lines and source layout are settled in
[INTERFACE_CONTRACTS.md](../INTERFACE_CONTRACTS.md).

## Gates that need a person

- **Console:** run the hardware package and later `P2EDIAG`; only that makes anything
  hardware-tested. Networking also needs an Ethernet adapter or a model with a port.
- **Owner approval:** pushing, releasing, license changes, destructive migrations, major scope
  changes.

## Shared resources

- **Emulator:** each worktree uses only its own private instance
  ([EMULATOR_INSTANCES.md](../EMULATOR_INSTANCES.md)). Timing-sensitive runs happen with no other
  build or emulator of ours running.
- **PS2Build SDK:** no install or update without the owner's approval.
- **Disk:** `C:` on the build machine has run out before. Builds set `TEMP` and `TMP` to a
  folder inside their worktree.
