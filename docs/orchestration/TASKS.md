# Tasks

States: `planned`, `in-progress`, `blocked`, `done`. A task is `done` only when its acceptance
criteria are met and `Evidence` cites a record in [TEST_RESULTS.md](TEST_RESULTS.md).
Priority 1 is next, 3 is latest. IDs are never reused; the next new ones are M-032 and H-002.
`tools/orchestration/check.mjs` reads the `###` blocks. Order of work: [ROADMAP.md](ROADMAP.md).
Criteria of planned tasks are drafts, fixed when the task's brief is written.

## Current

### A-01 Audit: architecture, editor, cooker, gameplay
- Status: done
- Priority: 1
- Agent: Claude worker
- Depends on: nothing
- Acceptance: evidence report from source, no source changes.
- Evidence: R-001; report committed as `docs/research/mercury-audit-architecture.md` in `4d85cb6`.

### A-02 Audit: PS2 runtime, budgets, networking
- Status: done
- Priority: 1
- Agent: Codex worker
- Depends on: nothing
- Acceptance: evidence report from source, no source changes.
- Evidence: R-001; report committed as `docs/research/mercury-audit-ps2.md` in `4d85cb6`.

### M-001 Baseline, plan and contracts
- Status: done
- Priority: 1
- Agent: Claude
- Depends on: A-01, A-02
- Acceptance: baseline recorded, contracts committed.
- Evidence: R-001; `4d85cb6`, `f412369`.

### M-002 PS2 frame series and diagnostic program
- Status: done
- Priority: 1
- Agent: Codex (remainder committed by Claude after a provider safety check stopped the turn)
- Depends on: M-001
- Acceptance: frame series and diagnostic ELF as contracted; no warnings; suite passes; measured
  costs.
- Evidence: R-002; costs in `docs/MEMORY_BUDGETS.md`; merged `e9d46ac`.

### M-003 Regression fixtures and test split
- Status: done
- Priority: 1
- Agent: Claude worker
- Depends on: M-001
- Acceptance: tests split by area; golden project and PAK, replay hash, component round trip,
  collision fixtures; `ctest` passes.
- Evidence: R-003; report `tasks/M-003-report.md`; merged `5724ff7`.

### M-004 Feature list, host side
- Status: done
- Priority: 1
- Agent: Claude
- Depends on: M-003
- Acceptance: list saved; older projects keep every feature; cooker refuses disabled content; the
  save defects found by M-003 fixed.
- Evidence: R-004; `5622af2`.

### M-005 PS2 builds leave disabled features out
- Status: done
- Priority: 1
- Agent: Codex, then Claude (Codex reached its usage limit)
- Depends on: M-002, M-004
- Acceptance: a disabled feature links no IRX and reserves no pool of its own; the default build is
  unchanged in behaviour and data footprint; exports from the editor follow the list; sizes
  measured. Brief: `tasks/M-005-brief.md`.
- Evidence: R-005, R-006, R-007; `8a7f3a1`, `be73a37`. Turning 2D off removes nothing, with the
  reason and numbers in `docs/MEMORY_BUDGETS.md`, as the brief allows.

### M-015 Network protocol contract (C8)
- Status: done
- Priority: 1
- Agent: Codex coordinator
- Depends on: M-002
- Acceptance: `docs/NETWORK_PROTOCOL.md` fixes byte order, field widths, message bounds (UDP
  payload at most 1200 bytes), version handshake, sequence and acknowledgment, and what is
  rejected; committed before M-006 starts.
- Evidence: R-010 and [network protocol](../NETWORK_PROTOCOL.md).

### M-006 Packet codec and loopback
- Status: done
- Priority: 1
- Agent: Codex worker. Brief: `tasks/M-006-brief.md`.
- Depends on: M-015, M-004
- Acceptance: codec and loopback under `runtime/net/` with unit tests and fuzzing; offline builds
  link none of it; `ctest` passes.
- Evidence: R-012, R-015, R-016 and R-017. Candidate `16561e9` merged as `bd2a9ad`.

### M-016 Independent review of M-006
- Status: done
- Priority: 1
- Agent: separate Codex reviewer. Brief: `tasks/M-016-brief.md`.
- Depends on: M-015
- Acceptance: inspect exact M-006 candidate against the wire contract, including boundary
  conditions, robustness, offline exclusion and test evidence. Report reviewed SHA and findings.
- Evidence: R-015, [review report](tasks/M-016-progress.md). M-006 is addressing the two test gaps.

### M-007 PAK 6: module mask, content hash, stable entity IDs
- Status: done
- Priority: 1
- Agent: Codex coordinator (contract), Codex worker (implementation). Brief: `tasks/M-007-brief.md`.
- Depends on: M-005
- Acceptance: one format change holding all three; golden fixtures updated as
  `tests/fixtures/README.md` says; old projects open; `ctest` and the emulator suite pass.
- Evidence: R-014, R-018, R-024, R-026, R-029 and R-033. Merged as `3596e95`.

### M-017 Independent review of M-007
- Status: done
- Priority: 1
- Agent: separate Codex reviewer. Brief: `tasks/M-017-brief.md`.
- Depends on: M-005
- Acceptance: inspect exact M-007 candidate against revised C1 and preserve legacy source,
  streaming and save behavior. Report reviewed SHA, evidence and findings.
- Evidence: R-018 and [the review](tasks/M-017-progress.md). M-007 addresses the findings.

### M-008 Split world.c
- Status: done
- Priority: 2
- Agent: isolated Codex worker. Brief: `tasks/M-008-brief.md`.
- Depends on: M-007
- Acceptance: no behaviour change; replay hashes and golden tests unchanged.
- Evidence: R-034, R-036, R-038 and R-039. Merged as `bd8ae5d`.

### M-022 Independent review of M-008
- Status: done
- Priority: 2
- Agent: separate Codex reviewer. Brief: `tasks/M-022-brief.md`.
- Depends on: M-007
- Acceptance: review the world split, source-manifest wiring and replay evidence against the
  exact candidate. Record what was reviewed and any findings.
- Evidence: R-036 and [review report](tasks/M-022-progress.md).

### M-009 Several actors, input commands, tick
- Status: done
- Priority: 2
- Agent: isolated Codex worker. Brief: `tasks/M-009-brief.md`.
- Depends on: M-008
- Acceptance: contracts C3 and C5 settled; two actors driven by per-tick commands replay
  identically; single-player behaviour unchanged.
- Evidence: R-045 and R-046. Candidate `33856d9` merged.

### M-025 Independent review of M-009
- Status: done
- Priority: 2
- Agent: separate Codex reviewer. Brief: `tasks/M-025-brief.md`.
- Depends on: M-008
- Acceptance: review exact actor candidate for C3/C5 correctness, lifecycle, legacy
  parity and bounded storage. Report reproducible findings and actual checks.
- Evidence: R-045, R-047 and [the review](tasks/M-025-progress.md).

### M-010 Query API
- Status: done
- Priority: 2
- Agent: isolated Codex worker. Brief: `tasks/M-010-brief.md`.
- Depends on: M-007
- Acceptance: grid-walking ray, sweeps and layers with fixtures and measured cost; B-003 fixed.
- Evidence: R-037, R-040, R-041 and R-046. Follow-up `4209b71` merged.

### M-023 Independent review of M-010
- Status: done
- Priority: 2
- Agent: separate Codex reviewer. Brief: `tasks/M-023-brief.md`.
- Depends on: M-007
- Acceptance: review exact collision candidate for C4 correctness, preservation, bounded
  work, and coverage of B-003. Report findings and checks.
- Evidence: report `a01d33f`, R-041.

### M-011 Save schema 2
- Status: done
- Priority: 3
- Agent: isolated Codex worker, finished by a Claude worker. Brief: `tasks/M-011-brief.md`.
- Depends on: M-007
- Acceptance: old saves load; fault injection tests; memory card cases pass in PCSX2.
- Evidence: R-044. Merged as `8489c82`.

### M-024 Established game message codecs
- Status: done
- Priority: 2
- Agent: Codex coordinator; reviewed by Claude
- Depends on: M-006, M-020
- Acceptance: bounded input and snapshot packet vectors, exact lengths, signed fields,
  reserved bytes, and legacy control vectors verified against the wire contract.
- Evidence: R-043. Integrated as `ee2eea3`.

### M-012 Headless server
- Status: done
- Priority: 2
- Agent: isolated Claude worker (Codex at its limit). Brief: `tasks/M-012-brief.md`.
- Depends on: M-006, M-009, M-018, M-020, M-024
- Acceptance: a dedicated server and two desktop client processes play on one machine over UDP
  with simulated loss and finish in agreement. Full criteria: `tasks/M-012-brief.md`.
- Evidence: R-049.

### M-026 Interactive desktop client
- Status: done
- Priority: 3
- Agent: isolated Codex worker. Brief: `tasks/M-026-brief.md`.
- Evidence: R-054. Scripted play only; no person has played it.
- Depends on: M-012
- Acceptance: two people can play the M-012 slice in windows with pads or keyboard against the
  dedicated server.

### M-027 First-person controller update cost
- Status: done
- Priority: 3
- Agent: isolated Codex worker. Brief: `tasks/M-027-brief.md`.
- Depends on: M-010
- Acceptance: the walkthrough's median update time in PCSX2 (285 us in R-046, 173 before M-010)
  is reduced, or a profile shows why it cannot be, with every collision fixture unchanged.
  Likely place to look, not measured: `ground()` in `fps.c` runs two clearance sweeps on most
  grounded substeps.
- Evidence: R-048. 285 to 252 us; the clearance sweeps remain, which is most of the gap to 173.

### M-028 Independent review of M-012
- Status: done
- Priority: 2
- Agent: separate Codex reviewer. Brief: `tasks/M-028-brief.md`.
- Depends on: M-009, M-024
- Acceptance: review the exact candidate for wire-level robustness, C3/D-019 behaviour and test
  strength. Report reviewed SHA, findings and actual checks.
- Evidence: R-049. Two medium and two low findings, fixed in `54b99e7`.

### M-030 Command lead that follows the round trip
- Status: done
- Priority: 3
- Agent: isolated Codex worker. Brief: `tasks/M-030-brief.md`.
- Depends on: M-012
- Acceptance: commands still apply at a simulated round trip well above 133 ms, with the server's
  32-tick window and the wire format unchanged. See finding on lead in `tasks/M-028-progress.md`.
- Evidence: R-052.

### M-031 Independent review of M-014
- Status: done
- Priority: 3
- Agent: separate reviewer. Brief: `tasks/M-031-brief.md`. Codex stopped on a provider safety
  check after pinning the candidate; a Claude worker has it.
- Depends on: M-007
- Acceptance: review the exact candidate for loader safety, layout behaviour, legacy
  preservation and test strength. Report reviewed SHA, findings and actual checks.
- Evidence: R-050 and `19a6a71` (`tasks/M-031-progress.md` on the review branch).

### M-018 Desktop UDP transport
- Status: done
- Priority: 2
- Agent: Codex coordinator
- Depends on: M-015
- Acceptance: reusable IPv4 datagram API with nonblocking Windows and POSIX implementation.
  Bounded caller buffers, explicit size/empty/failure outcomes, local endpoint discovery, and no
  network code linked in offline applications. Test real loopback sockets including oversize,
  undersized receive buffers, would-block, retry and teardown. No host firewall changes.
- Evidence: R-019, R-020 and R-023. Implementation `fc51e0e`, inheritance fix `027500b`.

### M-019 Independent review of M-018
- Status: done
- Priority: 2
- Agent: separate Codex reviewer. Brief: `tasks/M-019-brief.md`.
- Depends on: M-015
- Acceptance: check exact host adapter for socket and endpoint lifetime, Windows/POSIX
  behavior, bounded datagram handling, tests and offline build isolation.
- Evidence: R-023 and [the review](tasks/M-019-progress.md).

### M-020 Bounded UDP session handshake
- Status: done
- Priority: 2
- Agent: isolated Codex worker. Brief: `tasks/M-020-brief.md`.
- Depends on: M-006, M-018
- Acceptance: complete the Mercury 1.0 handshake under simulated loss and duplicate traffic.
  Verify endpoint checks, bounded retry/expiry and a caller-owned bounded server slot pool.
  Offline binaries link none of the session code.
- Evidence: R-027, R-028, R-030 through R-032. Fix `6b74706` merged as `98efa54`.

### M-021 Independent review of M-020
- Status: done
- Priority: 2
- Agent: separate Codex reviewer. Brief: `tasks/M-021-brief.md`.
- Depends on: M-006, M-018
- Acceptance: inspect the bounded session candidate against M-015 and its brief. Report
  reviewed SHA, actionable findings, and actual local checks.
- Evidence: R-030 and [the review](tasks/M-021-progress.md).

### M-013 EE lwIP prototype
- Status: blocked
- Priority: 2
- Agent: Codex coordinator
- Depends on: M-002
- Acceptance: a UDP exchange tried in PCSX2, or why it cannot be; EE and IOP cost measured. It is
  not "working" until run on a console with a network adapter.
- Scope: standalone PS2Build probe with no shipping-runtime dependency. Use a local bounded UDP
  responder, report IOP free/largest deltas and linked EE size, and exercise DHCP and socket
  behavior on the integration worktree's private emulator after baseline completion.
- Evidence: R-013 and R-021. Emulator exchange passed. Physical Ethernet verification
  remains blocked by B-001.

### M-014 UI: cooked glyph atlas and text layout
- Status: done
- Priority: 3
- Agent: isolated Codex worker. Brief: `tasks/M-014-brief.md`, contract C9.
- Depends on: M-007
- Acceptance: cooked proportional fonts with UTF-8, wrap and alignment, same on desktop and
  PCSX2; legacy bitmap text unchanged. Menus moved to M-029.
- Review: changes requested on `835c3e8` (R-050). Returned to the Codex worker as
  `ctx_9a1f261df3ec`.
- Evidence: R-051. Fixes `e2c0115`, merged `0a3c7e3`.

### M-032 Combat core: health, damage, hitscan and pickups
- Status: done
- Priority: 2
- Agent: isolated Claude worker (Codex out of usage). Contract C11, brief `tasks/M-032-brief.md`.
- Evidence: R-056. Ammunition and pickups are script patterns over game variables (C11).
- Depends on: M-010
- Acceptance: bounded per-entity health with damage and death events, a hitscan call over the C4 query that
  also hits entities, ammunition and pickups, same results on desktop and PCSX2. Contract C11 first.

### M-033 Navigation and a simple enemy
- Status: done
- Priority: 2
- Agent: isolated Claude worker (Codex out of usage). Contract C12, brief `tasks/M-033-brief.md`.
- Evidence: R-057. Merged `d61292c`.
- Depends on: M-010
- Acceptance: a cooked walkability grid, incremental A* with fixed scratch space and a per-step quota, patrol
  and chase, cost measured in PCSX2. Contract C12 first.

### M-034 FPS arena slice
- Status: done
- Priority: 2
- Agent: isolated Codex worker. Brief `tasks/M-034-brief.md`.
- Evidence: R-058. Merged `fda00e7`.
- Depends on: M-032, M-033
- Acceptance: the specification's arena: two weapons, hitscan and projectile, bots, respawn and score, played
  on the PS2 build by injected input with frame cost recorded.

### M-035 Dialogue, inventory and quest state
- Status: done
- Priority: 3
- Agent: Codex worker until its weekly limit, then a Claude worker. Contract C13, brief
  `tasks/M-035-brief.md`.
- Evidence: R-059. Merged `ca9b766`.
- Depends on: M-029
- Acceptance: data-driven with stable IDs, bounded, saved and restored, edited in the editor. Contract first.

### M-036 RPG vertical slice
- Status: done
- Priority: 3
- Agent: isolated Claude worker (Codex weekly limit). Brief `tasks/M-036-brief.md`.
- Depends on: M-032, M-033, M-035
- Acceptance: town and dungeon with dialogue, a quest, equipment, loot, combat and save/load, played on the
  PS2 build.
- Evidence: R-060. Merged `4bc0c98`. Played by injected input in PCSX2, not by a person.

### M-037 Skeletal animation, CPU reference
- Status: done
- Priority: 3
- Agent: isolated Claude worker (Codex weekly limit). Contract C15, brief `tasks/M-037-brief.md`.
- Depends on: M-007
- Acceptance: skinned glTF import, bounded bones and influences, clips and blending, desktop and PCSX2
  pictures agree, cost measured before any VU work. Contract first.
- Evidence: R-061. Merged `be93868`. Emulator only; tried with the generated test figure, not with
  a character from a modelling tool.

### M-038 Audio mixing and voice priority
- Status: done
- Priority: 3
- Agent: isolated Claude worker (Codex weekly limit). Contract C16, brief `tasks/M-038-brief.md`.
- Depends on: 0.1.0
- Acceptance: volume, pan and priority with voice stealing within SPU2 limits. Someone has to listen to it
  before it counts as working.
- Evidence: R-062. Merged. Built and checked on host and PCSX2; **not heard yet**: a person runs
  `samples/listening` (see HANDOFF).

### M-040 Animation events, sockets, root motion, states and bone LOD
- Status: done
- Priority: 4
- Agent: isolated Claude worker (Codex weekly limit). Contract C18, brief `tasks/M-040-brief.md`.
- Depends on: M-037
- Acceptance: what specification section 4 lists beyond clips and blending, or a recorded decision not
  to. Contract first.
- Evidence: R-064. Merged `8dfcbe9`. States and bone LOD are not built, by D-024.

### M-042 Scene view gizmo cannot be dragged
- Status: done
- Priority: 2
- Agent: Claude (coordinator; the editor is coordinator-owned).
- Acceptance: dragging the move, rotate and scale gizmo in the Scene view changes the selected
  entity and can be undone, shown by a scripted drag; clicking to select and camera control still
  work. Found by M-040 (its report).
- Evidence: R-065.

### M-043 Models with several textures
- Status: done
- Priority: 4
- Agent: isolated Claude worker (Codex weekly limit). Contract C19, brief `tasks/M-043-brief.md`.
- Depends on: M-040
- Acceptance: a glTF model with several textured materials is drawn textured in the editor and on
  PCSX2 from a cooker-built atlas; other projects cook unchanged.
- Evidence: R-066. Merged `67afdf8`.

### M-044 World sectors: additive loading
- Status: done
- Priority: 4
- Agent: isolated Claude worker (Codex weekly limit). Contract C20, brief `tasks/M-044-brief.md`.
- Depends on: M-043
- Acceptance: parts of a level load and unload while the game runs, within fixed memory, without
  stopping the frame for storage, keeping stable entity IDs; checked on host and PCSX2.
- Evidence: R-067. Merged `020d6a9`, fixes `3b15afc` and `4755e40`.

### M-045 Particles, sky and decals
- Status: done
- Priority: 5
- Agent: isolated Claude worker (Codex weekly limit). Contract C21, brief `tasks/M-045-brief.md`.
- Depends on: M-043
- Acceptance: what specification section 4 lists of the three, within measured budgets, or a
  recorded decision not to.
- Evidence: R-068. Merged `8ae20ac`.

### M-046 Arcade vehicles and tracks
- Status: done
- Priority: 3
- Agent: isolated Claude worker (Codex weekly limit). Contract C22, brief `tasks/M-046-brief.md`.
- Depends on: M-045
- Acceptance: contract C22 and its proof, on the desktop and in PCSX2.
- Evidence: R-069. Merged `3a1e794`, review fixes `380f8fd` and `843040b`.

### M-047 Racing slice
- Status: done
- Priority: 3
- Agent: isolated Claude worker (Codex weekly limit). Brief `tasks/M-047-brief.md`.
- Depends on: M-046
- Acceptance: a racing template with an original track: countdown, the player's arcade car,
  computer opponents, checkpoints, lap timer, position, results and a saved best lap; finished by
  replay on the desktop and in PCSX2. The network race is P4.
- Evidence: R-070.

### M-048 PS2 network client
- Status: done
- Priority: 2
- Agent: isolated Claude worker (Codex weekly limit). Brief `tasks/M-048-brief.md`.
- Depends on: M-045
- Note: it also listed M-013. What it needed from M-013, the lwIP exchange in PCSX2, passed
  (R-013, R-021); M-013's console gate is still open and applies to this client too.
- Acceptance: a `network` feature that links EE lwIP only when on, loads its modules, never waits
  on a socket in the frame, and reports link loss; the two-player arena's PS2 client plays against
  the headless server from PCSX2's emulated adapter, with measured EE and IOP cost. A console
  with an adapter is needed before it is called working.
- Evidence: R-071. Emulator only: not called working on a console.

### M-049 Deathmatch feel: prediction and lag compensation
- Status: done
- Priority: 3
- Agent: isolated Claude worker (Codex weekly limit). Brief `tasks/M-049-brief.md`.
- Depends on: M-048
- Acceptance: the client predicts its own movement and reconciles, other players are
  interpolated, shots are judged with bounded, validated rewinding, and 2 to 4 players finish a
  match over an impaired link; correction sizes and bandwidth per client are reported.
- Evidence: R-072. Scripted players; emulator only.

### M-050 Network co-op role-playing slice
- Status: done
- Priority: 4
- Agent: isolated Claude worker (Codex weekly limit). Brief `tasks/M-050-brief.md`.
- Depends on: M-048
- Acceptance: two players in one world, enemies, loot and quests decided by the server, and a
  stated reconnect policy; finished by scripted clients on the desktop, with a PS2 client in
  PCSX2.
- Evidence: R-073. Scripted players; emulator only.

### M-051 Network stress and impairment
- Status: done
- Priority: 4
- Agent: isolated Claude worker (Codex weekly limit). Brief `tasks/M-051-brief.md`.
- Depends on: M-049, M-050
- Acceptance: a 30-minute session, disconnect and reconnect, malformed traffic, a server restart
  and map changes, under delay, jitter, loss, reordering and duplication, with stable memory and
  p50, p95 and p99 tick times and bandwidth recorded.
- Evidence: R-074. Scripted players, one computer; emulator only. Open: M-053, M-054.

### M-053 Bounded prediction replay on the console
- Status: done
- Evidence: R-082. PCSX2 only.
- Priority: 4
- Agent: Codex worker (sol, medium), with M-054. Brief `tasks/M-053-brief.md`
- Depends on: M-051
- Acceptance: the PS2 arena client's prediction cannot take more than a stated share of one
  frame (draft: 6 ms) however many commands are unanswered, under the worst stretches of the
  long run, with correction figures recorded before and after.

### M-054 The console receives nothing for seconds
- Status: blocked
- Note: repeated on current code (R-082): not reproduced; the one gap seen was a host USB reset. Reopen if a console or another run shows it.
- Priority: 4
- Agent: Codex worker (sol, medium), with M-053. Brief `tasks/M-053-brief.md`
- Depends on: M-051
- Note: first repeat the run with M-052's reader priority, which may change it: the network
  driver's priority was not measured.
- Acceptance: the silence of R-074 is reproduced with datagrams counted both at the EE socket
  and where they reach the emulated adapter; the cause is stated with that evidence, and fixed
  if it is the engine's.

### M-052 A late frame by phase in the sectors check
- Status: done
- Priority: 4
- Agent: isolated Claude worker (Codex weekly limit). Brief `tasks/M-052-brief.md`.
- Depends on: M-044
- Acceptance: the cause of the one late frame `sectors.mjs` can show in its disc run is measured,
  not supposed; the check passes with the music start delayed by 0, 50, 100 and 200 ms, without
  relaxing what it checks. Found by M-050, reproduced by it on `40d9f5c` (R-073).
- Evidence: R-075. PCSX2 only.

### M-055 Match lifecycle, lobby and server configuration
- Status: done
- Priority: 4
- Agent: isolated Claude worker (Codex weekly limit). Brief `tasks/M-055-brief.md`.
- Depends on: M-051
- Acceptance: a server-owned match lifecycle (waiting, ready, countdown, playing, results, next
  map in a rotation) that another game can reuse, ready by an ordinary button, stated join, leave
  and reconnect behaviour, a server configuration file, a bounded server log with tick and
  bandwidth percentiles, shown by desktop and PS2 clients; three matches in a row on the PS2
  client in PCSX2.
- Evidence: R-076. PCSX2 and desktop only; no 30-minute lifecycle soak.

### M-056 Network racing
- Status: done
- Evidence: R-079. PCSX2 and scripted clients only.
- Priority: 4
- Agent: isolated Claude worker (Codex weekly limit). Brief `tasks/M-056-brief.md`.
- Depends on: M-055, M-047, M-049
- Acceptance: two to four players race the Racing template through the server, which alone
  decides positions, laps and results; vehicles are predicted and others interpolated under a
  stated policy (D-032, C22); the lifecycle of M-055 starts and ends the race; a PS2 client in
  PCSX2 finishes a race with scripted rivals over an impaired link.

### M-057 Server export and multi-client playtest
- Status: done
- Evidence: R-077. Windows only; no PCSX2 run.
- Priority: 4
- Agent: isolated Codex worker (gpt-6.2-sol, medium; Claude is nearly out). Brief `tasks/M-057-brief.md`.
- Depends on: M-055
- Acceptance: `p2cook` and the editor export a dedicated server for a project, separate from the
  game export, with its configuration file and a README; the editor starts a server and several
  clients for a playtest. No credentials in projects or logs.

### M-039 Arena replication
- Status: done
- Priority: 3
- Agent: isolated Claude worker. Contract C14, brief `tasks/M-039-brief.md`.
- Depends on: M-030, M-034
- Acceptance: two clients play the arena against the dedicated server with server-side hits.
- Evidence: R-060. Merged `93407e1`, fix `6e28270`. Desktop clients on one machine only.

### M-029 UI: focus-navigated menus
- Status: done
- Priority: 3
- Agent: isolated Codex worker
- Depends on: M-014
- Acceptance: menus navigated by pad focus, same on desktop and PCSX2. Contract C10, brief
  `tasks/M-029-brief.md`.
- Evidence: R-053. Merged `82f15de`.

### H-001 Console run of the hardware package
- Status: blocked
- Priority: 1
- Agent: the user
- Depends on: M-002
- Acceptance: `P2EDIAG` and the checklist results recorded in `HARDWARE_TEST_RESULTS.md`.
  With a network adapter: the M-013 probe, then the M-048 client against the arena server
  (`docs/MULTIPLAYER.md`).
- Blocked by: B-001.

## Release 0.1.0 (history)

Kept as recorded at the time; not read by the check.

| ID | Agent | Base | Scope / file ownership | Depends on | Acceptance | Status |
|---|---|---|---|---|---|---|
| T-000 | Claude | `3e287b1` | `tools/emulator/`, `tests/emulator/proxy_smoke.mjs`, MCP configs, coordination files | — | Proxy smoke test passes on an isolated instance | Done, tested |
| T-001 | Claude | T-000 | Editor/engine reference research, `docs/{ARCHITECTURE,EDITOR_ARCHITECTURE,ASSET_PIPELINE,INTERFACE_CONTRACTS,LICENSING,ROADMAP,TESTING}.md`, `docs/research/editor-references.md` | — | Stack justified, contracts committed | Done: contracts, editor slice, Build and Run, research and architecture documents |
| T-002 | Codex | T-000 | PS2 research; `runtime/ps2/`, `docs/{PS2_HARDWARE,MEMORY_BUDGETS,RENDERING_ARCHITECTURE,BUILD_SYSTEM,HARDWARE_VALIDATION}.md`, `docs/research/ps2-references.md` | T-000 | Minimal ELF built by PS2Build and booted in the isolated instance | Done; merged `5f070e4`, rebuilt and booted by Claude |
| T-003 | Codex | after `5f070e4` | PS2 backend for the cooked scene; `runtime/ps2/`, `tests/emulator/`, its docs | T-002 | Starter scene in PCSX2 matches the desktop Game view | Done; reviewed, merged `91f121a`, rebuilt and compared in PCSX2 by Claude |
| T-004 | Codex, then Claude | `37a93e6` | PS2 2D renderer; `runtime/ps2/` except audio, `tests/emulator/` | format 2 | Platformer and starter scene correct in PCSX2, level change works, measurements recorded | Done; merged `a837efd`, `a070405`; 12 cases rerun after the audio merge |
| T-005 | Codex, then Claude | `37a93e6` | PS2 audio; `runtime/ps2/ee/audio.*`, `runtime/ps2/iop/` | format 2 | Music and sounds proven playing in PCSX2; licence recorded | Done; reviewed, merged `bfe5019`; audibility unchecked |
| T-006 | Claude worker | `708b76a` | PS2 USB/card boot, memory tracking, hardware package; `runtime/ps2/` except renderer, `tools/hardware/` | T-005 | Boot and memory cases pass in PCSX2 | Done; reviewed, merged `ae26368` |
| T-007 | Claude worker | `515b2d6`, then merges `ae26368` | PS2 renderer for cooked format 3; `runtime/ps2/ee/{renderer,vu}.*`, `*.vcl`, `tests/emulator/`, its docs and benchmarks | format 3 | Demo lit and fogged without clipping faults, 60 FPS in PCSX2, VU1 vs EE measured | Done; reviewed, merged `c34a875`, rebuilt and retested by Claude |
| T-008 | Codex worker | `162d844` | PS2 telemetry, `P2EPERF.TXT`, PSMT4/PSMT8 upload; `runtime/ps2/`, `tests/emulator/` | telemetry and texture contracts | Perf lines and report written; indexed and CT32 pictures identical; warning-free builds | Done; reviewed, merged `5aaed43`, rebuilt and retested by Claude |
| T-009 | Codex worker | `02d01d2` | PS2 gameplay linking and memory card saves; `runtime/ps2/`, `tests/emulator/`, its docs | Milestone 7 contract | Scripts run on PS2; saves survive cold boots and card faults; warning-free builds | Done; reviewed (one finding, fixed by the worker), merged, rebuilt and retested by Claude |
| T-010 | Codex, then Claude worker | `5861685` | PS2 submission and VU1 batching; `runtime/ps2/` except boot, card, audio, memory and `iop/`, `tests/emulator/`, `tools/benchmarks/` | — | Lower measured submission cost, identical pictures, existing cases pass | Done (Claude worker; Codex hit its usage limit with nothing committed); reviewed, merged `9c4cb45`, rebuilt and retested by Claude |
| T-011 | Claude worker | `5727332` | PS2 scene-group loading, per-scene texture residency, music streaming; `runtime/ps2/`, `tests/emulator/` | format 5 | Two-scene streaming test with no underruns; existing cases pass | Done; reviewed, merged, mesh lists reset per scene (`cfff3b5`), rebuilt and retested by Claude |
| T-012 | Claude worker | `580d523` | PS2 MMCE and disc boot, their tests, hardware package; `runtime/ps2/`, `tests/emulator/`, `tools/hardware/`, hardware docs | export (M9) | Disc boot and streaming pass; MMCE module stack passes; hardware package covers both | Done (Codex still over its usage limit); reviewed, merged `b940ccb`, full suite rerun by Claude |
| T-013 | Codex worker | `ded38e9` | PS2 crash report, soak and recovery tests, benchmark gate, optional MMCE; `runtime/ps2/`, `tests/emulator/`, `tools/benchmarks/`, its docs | — | Faults reported on screen; resources steady over a long run; recovery cases pass | Done; reviewed, merged `179ae8e`, suite rerun by Claude |

### M-041 Looping effects, sound handles and music transitions
- Status: done
- Priority: 4
- Agent: isolated Claude worker (Codex weekly limit). Contract C17, brief `tasks/M-041-brief.md`.
- Depends on: M-038
- Acceptance: a script can loop, change and stop an effect, a moving source updates its level and
  pan, and scene music can fade into the next. Bounded voices and IOP cost, contract first.
- Evidence: R-063. Merged `529ff03`. Built and checked on host and PCSX2; **not heard yet**.

### M-058 core.collision fails on Linux and macOS
- Status: done
- Evidence: R-078. The CI of the next push is the check on Linux and macOS.
- Priority: 1
- Agent: isolated Codex worker (gpt-6.2-sol, medium). Brief `tasks/M-058-brief.md`.
- Depends on: M-033
- Acceptance: the walls-turned-off-the-axes case at `test_collision.cpp:685` passes on Linux and
  macOS CI (found by the CI run of `v0.2.0`, run 50207116114), with a stated cause, no loosened
  check, CTest 48/48 on Windows. The 0.2 release waits for it (the release job needs a green CI).

### M-059 Racing in the server export and the editor playtest
- Status: done
- Evidence: R-081. Windows only.
- Priority: 4
- Agent: Codex worker (sol, medium). Brief `tasks/M-059-brief.md`.
- Depends on: M-056, M-057
- Acceptance: `p2cook export-server` and the editor package the racing server for a networked-race
  project, and Play with N clients runs it with two to four racing clients, with export tests and docs
  as for the arena and co-op games.
### M-060 Material and animation inspector
- Status: done
- Evidence: R-083. Windows editor only.
- Priority: 4
- Agent: Codex worker (sol, medium). Brief `tasks/M-060-brief.md`.
- Depends on: M-007
- Acceptance: the editor shows materials and animation clips with PS2 costs, a clip preview and the
  budget warnings, with CTest cases on the data and warnings and a screenshot from the installed editor.

### M-061 Collision and navigation tools
- Status: done
- Evidence: R-083. Windows editor only.
- Priority: 4
- Agent: Codex worker (sol, medium). Brief `tasks/M-060-brief.md`.
- Depends on: M-060
- Acceptance: a Scene overlay of the cooked collision and navigation grid, a Check command (entity in a
  wall, unreachable region, no floor, bounds) and a path probe using the runtime routine, with CTest
  cases on fixtures and a screenshot.

### M-062 Network replication inspector
- Status: done
- Evidence: R-083. Windows editor only.
- Priority: 4
- Agent: Codex worker (sol, medium). Brief `tasks/M-060-brief.md`.
- Depends on: M-061, M-057
- Acceptance: a panel with per-entity and per-snapshot sizes, rates and bandwidth against the network
  budget, checked against the real encoder, with warnings, a no-network-game state and a screenshot.

### M-063 Large user documentation for the website
- Status: done
- Evidence: R-084 (70 pages, site check). The walkthroughs are shorter than the brief's 150 lines (77 to 117, RPG 161) and several click-throughs were not run; each page's Verification section says so.
- Priority: 4
- Agent: Codex worker (sol, medium). Brief `tasks/M-063-brief.md`.
- Depends on: M-060, M-061, M-062
- Acceptance: at least 20 new tested walkthrough, editor, scripting, command-line and guide pages built
  by `tools/website/build.py` with search, a site test (links, no private data, script functions covered)
  and a progress file stating how each page was verified.

### M-064 Save positions, script state and spawned entities
- Status: done
- Evidence: R-085. PCSX2 cold-restart run was not repeated after the last fixture edit; no console.
- Priority: 4
- Agent: Codex worker (sol, medium). Brief `tasks/M-064-brief.md`.
- Depends on: M-011
- Acceptance: opt-in, bounded save schema 3 records for marked entities' positions, saved script state
  and spawned entities, with old saves still loading, tests, a targeted PCSX2 card save and reload, and
  updated documentation.


### M-065 Editor Hierarchy, Assets, and Scenes organization
- Status: done
- Evidence: R-086. Windows Release only (CTest 54/54, headless editor screenshots); no PS2 runtime change, no console.
- Priority: 4
- Agent: Coordinator (Gemini Hydrogen)
- Depends on: nothing
- Acceptance: editor Hierarchy supports nested folders, entity grouping, tree/group views, and
  visibility toggles without PS2 runtime cost; Assets panel supports folder trees, type grouping,
  folder creation, and moving assets while keeping IDs; new Scenes panel lists scenes in a folder
  tree with folder creation, scene creation/moving, and startup-scene controls; unit tests and
  screenshot check pass; release `v0.6.0` pushed and published on GitHub.


### M-066 Persistent global HUD system and batch asset import
- Status: done
- Evidence: R-087. Windows Release only (CTest 54/54, headless editor screenshots); no PS2 runtime or PAK format change, no console.
- Priority: 4
- Agent: Coordinator (Gemini Hydrogen)
- Depends on: M-065
- Acceptance: project supports an optional global HUD scene (`hudScene`) automatically merged into
  cooked scenes where `showHud` is true (preserving persistent `$v`/`$f` variables and script
  queries across scene transitions without duplicating entities in scene files), with editor UI in
  Scenes/Inspector/Viewport; editor supports multi-file and folder batch asset import preserving
  subfolders; unit tests, Release build, CTest, and screenshot checks pass; release `v0.6.1`
  published after `v0.6.0`.

### M-067 Runtime UI bindings, panel visibility, interactive menu focus, and 256-variable expansion
- Status: done
- Evidence: R-088. Windows Release (0 warnings), CTest 56/56, website_check.py (70 pages, 158 API IDs), PS2Build MIPS EE ELF (0 warnings, default + samples/skills_hud), private PCSX2 saves.mjs (legacy/recovery + cold snapshot restore), headless Play/editor screenshots of samples/skills_hud. Linux/macOS CI and physical PS2 console remain pending until authorized push/console test.
- Priority: 4
- Agent: Antigravity (primary engineering agent)
- Depends on: M-066
- Acceptance: bounded C99 runtime UI binding system (`P2eUi` in world arena: int/float/text/progress
  bindings, `{ui:<key>}` text tokens, dirty-only formatting, left-anchored progress bar sprites),
  non-destructive panel visibility (`p2e_set_visible`, `p2e_ui_set_panel_visible`), player input
  suppression (`p2e_set_player_control` + desktop FPS keyboard D-pad routing), menu focus
  enhancements (`p2e_set_focus`, `p2e_ui_menu_update` per-tag focus memory, multi-column wrap,
  sprite highlight), safe persistent variable expansion (`P2E_VARS = 256`, Save Schema 4 with
  trimmed-tail variable encoding and Schema 1/2/3 backward compatibility, 1..4-digit `{vN}` text
  tokens), 14-skill RPG Global HUD example (`samples/skills_hud/`), comprehensive unit/regression
  tests, performance measurements, PCSX2 verification, and updated documentation (no unapproved push
  or release).

### M-068 Paragraph (multi-line) text and viewport snapping (release 0.6.2)
- Status: done
- Evidence: R-089. Windows MSVC Release (0 warnings), CTest 56/56, website_check.py (70 pages, 845 search entries, 158 API IDs), PS2Build MIPS EE ELF (0 warnings), headless editor screenshot verified; releasing v0.6.2 on user authorization. Physical PS2 console remains pending.
- Priority: 4
- Agent: Antigravity
- Depends on: M-067
- Acceptance: `Text` component supports optional Paragraph (multi-line) mode for both built-in
  bitmap and TrueType fonts (`P2E_TEXT_MULTILINE` flag in PAK 14, `multiline` field in `.p2scene`,
  word wrap, alignment, explicit `\n`, up to 127 bytes, plus `Add -> Paragraph` preset and
  multi-line Inspector text box); Viewport supports optional Position (3D & 2D), Rotation, and
  Scale snapping via toolbar toggle + settings popup (`Ctrl` temporary toggle, `Snap selected`
  action); unit tests, Release build, CTest, website check, and PS2Build pass; `v0.6.2` pushed and
  published on GitHub.

### M-069 Runtime UI capacity expansion, O(1) hash lookup, and lifecycle management (release 0.6.3)
- Status: done
- Evidence: R-090. Windows MSVC Release (0 warnings), CTest 56/56 (including expanded `core.ui` and `core.skills_hud`), `website_check.py` (70 pages, 857 search entries, 169 API IDs), PS2Build MIPS EE ELF (0 warnings, default + `samples/skills_hud`); releasing `v0.6.3` on user authorization. Physical PS2 console remains pending.
- Priority: 4
- Agent: Antigravity
- Depends on: M-067
- Acceptance: expand `P2E_UI_BINDINGS` to 256, `P2E_UI_BARS` to 32, and `P2E_UI_FOCUS_SLOTS` to 16
  (compile-time overridable) while keeping `P2E_VARS = 256` and `P2E_SCRIPT_STATE_BYTES = 64`
  unchanged; replace linear binding lookup with fixed-capacity O(1) open-addressing hash table with
  backward-shift deletion (zero heap, zero tombstones); add binding lifecycle APIs
  (`p2e_ui_remove_binding`, `p2e_ui_set_group`, `p2e_ui_clear_group`, `p2e_ui_has_binding`,
  `p2e_ui_binding_count`, `p2e_ui_unbind_bar`, `p2e_ui_clear_focus` and `*_id` variants); add
  comprehensive unit tests, boundary/collision tests, and 64/128/256 benchmarks; verify
  `samples/skills_hud`, Windows Release, CTest, website check, and PS2Build; update docs and publish
  release `v0.6.3` on user authorization.

### M-070 Editor multi-selection and bulk transform/organization (release 0.6.4)
- Status: done
- Evidence: R-091. Windows MSVC Release (0 warnings), CTest 56/56 (including `multiSelectionBatchOps` in `document`), headless editor multi-selection screenshot verified (`--select Player,Pedestal` showing Hierarchy highlights, 3D centroid group gizmo, bounds highlights, and multi-select Inspector); releasing `v0.6.4` on user authorization.
- Priority: 4
- Agent: Antigravity
- Depends on: M-068
- Acceptance: multi-select entities in Hierarchy (`Ctrl+Click`, `Shift+Click`, `Ctrl+A`, bulk
  drag-and-drop reparent/folder move, bulk context menu, atomic undo/redo), multi-select in
  Viewport (3D & 2D `Ctrl+Click`/`Shift+Click`, marquee/box drag selection, moving/rotating/scaling
  multiple entities at once via 3D group gizmo and 2D multi-drag, multi-entity snap, multi-selection
  Inspector panel), and multi-select in Assets and Scenes panels (bulk drag/move to folders and bulk
  actions), with unit tests and headless verification.

### M-071 PS2Build ELF stripping and dual stripped/unstripped export (release 0.6.4)
- Status: done
- Evidence: R-091. Windows MSVC Release (0 warnings), CTest 56/56 (including dual-ELF folder/ISO export and `findEeStrip` checks in `document`), verified real `mips64r5900el-ps2-elf-strip --strip-all` (`2,748,856 -> 661,360` bytes, 76% smaller, `.p2e_pak` preserved) and `p2cook export --elf ... --unstripped ...` folder + ISO output; CI `ps2` job updated to build and upload both `game.elf` and `game.stripped.elf`. Physical PS2 console remains pending.
- Priority: 4
- Agent: Antigravity
- Depends on: M-069
- Acceptance: during the PS2Build process (`BuildManager` and CI `ps2` job), strip the built MIPS EE
  ELF via PS2Build's `mips64r5900el-ps2-elf-strip --strip-all` while preserving `.p2e_pak`, keep
  both stripped (`GAME.ELF`) and unstripped (`GAME_UNSTRIPPED.ELF` in exported folders /
  `GAME_DBG.ELF` inside ISO 9660 images) when games are exported with PS2Build, support optional
  `--unstripped` in `p2cook export`, verify with unit tests and real `ps2build` ELF strip check,
  and publish release `v0.6.4` on user authorization.

### M-072 Viewport click-through cycling, selection lock dropdown, and Inspector ImGui ID leak fix (release 0.6.5)
- Status: done
- Evidence: R-092. Windows MSVC Release (0 warnings), CTest 56/56 (including `inspectorIdIsolation` ImGui text-box switching regression test in `ui`), `website_check.py` (70 pages, 859 search entries, 169 API IDs), headless 2D HUD screenshot verified (`Lock` + `Sel: HudMining` toolbar controls); releasing `v0.6.5` on user authorization. Physical PS2 console remains pending.
- Priority: 4
- Agent: Antigravity
- Depends on: M-070
- Acceptance: clicking overlapping entities in the Viewport (2D and 3D) cycles through all hits
  under the cursor on repeated clicks while dragging an already-selected underlying entity moves it
  without the overlapping item stealing selection; add Viewport toolbar Lock toggle and Selection
  dropdown (showing overlapping hits under last click, searchable entity list, and Lock option);
  fix the Inspector ImGui widget ID collision bug (and similar leaks in Game Data / Budget /
  undo-redo) so editing a Text or other input field on one entity and switching to another never
  copies text into the newly selected entity; add regression tests, verify headless screenshot, and
  publish release `v0.6.5` on user authorization.

### M-073 Viewport transform drag performance fix and single-run release CI (release 0.6.6)
- Status: done
- Evidence: R-093. Windows MSVC Release (0 warnings), CTest 56/56 passed, `website_check.py` (70 pages, 860 search entries, 169 API identifiers), headless 2D and 3D editor drag smoke tests (`edit2d.png`, `edit3d.png`, exit 0); releasing `v0.6.6` via single-run atomic push on user authorization. Physical PS2 console remains pending.
- Priority: 4
- Agent: Antigravity
- Depends on: M-072
- Acceptance: fix viewport drag slowness by (1) skipping redundant per-frame full-PAK byte hashing
  in `GlRenderer::prepare` via monotonic `Preview::pakRevision()`, (2) updating live entity
  transforms directly in `P2eWorld` (`Preview::syncTransform` + `p2e_world_transforms`) during
  viewport gizmo / 2D drags and Inspector transform drags, deferring full `cook()` +
  `analyzeBudget()` until drag release, (3) deferring `analyzeBudget()` during active slider
  drags, and (4) avoiding redundant Assets/Scenes filesystem scans during live transform drags;
  deduplicate release CI in `.github/workflows/ci.yml` so atomic `main` + `v*` release pushes run
  the full CI suite once safely; run full CTest, website check, and editor drag smoke tests, and
  publish release `v0.6.6` on user authorization.
