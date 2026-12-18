# Status

As of 2026-12-18. Synced with code at: `b3fea4f`

| | |
|---|---|
| Phase | P4 of the general-purpose engine; P3 closed with R-075 on desktop and PCSX2 ([roadmap](ROADMAP.md)) |
| Active milestone | P4: next is M-053/M-054 and the editor authoring tasks (M-055 to M-058 done) M-013 awaits console Ethernet validation |
| Branch | `mercury/integration` |
| Providers | Claude coordinates (D-018). Codex weekly limit until 2026-12-22T00:38Z (B-006) |
| Workers running | M-053/M-054 and M-059 (Codex) |
| Published | Release 0.1.0 (tag `v0.1.0`). Nothing from this phase is pushed |
| Hardware | Nothing has run on a console |

## Done this phase

| Task | What | Proof |
|---|---|---|
| M-001 | Specification adopted, audits, roadmap, contracts | R-001 |
| M-002 | Frame series over every present, IOP memory probe, PS2 diagnostic program | R-002 |
| M-003 | Tests split by area, golden fixtures, replay, round trip, collision | R-003 |
| M-004 | Feature list in the project (format 3), three save fixes | R-004 |
| M-005 | PS2 builds and exports leave disabled features out | R-005, R-006, R-007 |
| M-015 | Version 1.0 network wire contract | R-010 |
| M-006 | Optional codec, receipt window and bounded loopback | R-012, R-015–R-017 |
| M-018 | Nonblocking desktop UDP transport | R-019, R-020, R-023 |
| M-020 | Bounded, endpoint-bound session handshake | R-027–R-032 |
| M-007 | PAK 6 hashes, module requirements and stable IDs | R-024, R-026, R-029, R-033 |
| M-023 | Independent collision review and reproductions | R-041 |
| M-008 | Shared 2D controller and render sources split | R-034, R-036, R-038, R-039 |
| M-024 | Input and snapshot packet codecs | R-043 |
| M-011 | Save schema 2 with version 1 import | R-044 |
| M-009 | Two actors with independent tick commands | R-045, R-046 |
| M-010 | Collision queries and first-person fixes | R-046 |
| M-027 | Cheaper collision casts | R-048 |
| M-012 | Headless two-player server | R-049 |
| M-014 | TrueType glyph atlas, wrap and alignment | R-050, R-051 |
| M-029 | Pad-navigated menus | R-053 |
| M-030 | Command lead follows the round trip | R-052 |
| M-026 | Windowed two-player desktop client | R-054 |
| M-032 | Health, damage and hitscan calls for scripts | R-056 |
| M-033 | Navigation grid, path search, scripted enemy (PAK 8) | R-057 |
| M-034 | Arena shooter template: two weapons, three bots, score | R-058 |
| M-035 | Items, quests and dialogue, edited in the editor and saved (PAK 9) | R-059 |
| M-036 | Role-playing sample with real-time and turn-based combat | R-060 |
| M-039 | Two-player arena over the network, desktop clients | R-060 |
| M-037 | Skeletal animation, CPU skinning (PAK 10) | R-061 |
| M-038 | Audio mixing and voice priority, not yet heard | R-062 |
| M-041 | Looping effects, sound handles, music fades, not yet heard | R-063 |
| M-040 | Animation events, attachments, root motion (PAK 11) | R-064 |
| M-042 | Scene view gizmo can be dragged | R-065 |
| M-043 | Models with several textures, cooked atlas | R-066 |
| M-044 | World sectors loaded near the camera (PAK 12) | R-067 |
| M-045 | Particle emitters, sky and placed decals (PAK 13) | R-068 |
| M-046 | Arcade vehicles, tracks, chase camera, computer driver (PAK 14) | R-069 |
| M-047 | Racing template, Sunspur Circuit | R-070 |
| M-048 | PS2 network client, checked in PCSX2 only | R-071 |
| M-049 | Prediction, interpolation, lag compensation, four players | R-072 |
| M-050 | Two-player co-op role-playing over the network, console client without 3D | R-073 |
| M-051 | Thirty-minute and hostile network runs; join requests can no longer hold every seat | R-074 |
| M-052 | The music reader runs below the ROM's file server; a late frame by timing phase is gone | R-075 |

## Since the last release, in short

Projects list their features and console builds follow that list. A telemetry series covers every
frame, a diagnostic program is in the hardware package, and two safety and three save defects are
fixed. See [CHANGELOG.md](../../CHANGELOG.md). What each engine area has been tested on is in
[DEVELOPMENT_STATUS.md](../../DEVELOPMENT_STATUS.md).
