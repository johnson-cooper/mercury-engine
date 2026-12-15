# Agent coordination

Committed files and Orca task mail are the source of truth. Worktrees do not see each
other's uncommitted changes. The task graph is in [MERCURY_ROADMAP.md](MERCURY_ROADMAP.md).

## Current phase: general-purpose engine (from 2026-12-14)

Integration branch `mercury/integration`, base `ef0d3f1` (0.1.0 plus the specifications).
Orca run `run_851f81da7626`. At most one Claude and one Codex implementation worker at a time.

| ID | Agent / model | Workspace | Base | Paths it owns | Depends on | Acceptance | Status |
|---|---|---|---|---|---|---|---|
| A-01 | Claude worker (claude-sonnet-5-5, medium) | integration, read-only | `ef0d3f1` | `build/audit/` | — | Evidence report | Done |
| A-02 | Codex worker (gpt-6.3-astra, high) | integration, read-only | `ef0d3f1` | `build/audit/` | — | Evidence report | Done |
| M-001 | Claude | integration | `ef0d3f1` | contracts, plan, docs | A-01, A-02 | Baseline recorded, contracts committed | Done (`4d85cb6`) |
| M-002 | Codex | `mercury-ps2-diag` | M-001 | `runtime/ps2/**`, `tests/emulator/**`, `tools/hardware/**`, `tools/benchmarks/**`, their docs | M-001 | Frame series and diagnostic ELF as contracted; no warnings; suite passes; measured costs | Done. Codex; turn stopped by a provider safety check after its code was committed, remainder committed by Claude. Reviewed, merged `e9d46ac`; suite on the merged tree: 4 warning-free builds, 32 emulator checks passed |
| M-003 | Claude worker | `mercury-fixtures` | M-001 | `tests/unit/**`, `tests/fixtures/**`, `CMakeLists.txt` | M-001 | Tests split by area; golden project and PAK, replay hash, component round trip, collision fixtures; `ctest` passes | Done; reviewed, merged `5724ff7`; `ctest` 21/21 on the merged tree |
| M-004 | Claude | integration | `5724ff7` | project format, cooker, editor, tests | M-003 | Feature list saved, older projects keep all, cooker refuses, save bugs fixed | Done; `ctest` 21/21, export through PS2Build |
| M-005 | Codex | `codex-ps2-runtime` (branch `mercury/ps2-features`) | M-004 | `runtime/ps2/**`, `tests/emulator/**`, its docs; the coordinator then does `editor/app/build.*` and budgets | M-002, M-004 | A disabled feature links no IRX and reserves no pool; default build unchanged; sizes measured | Done. Codex wrote the runtime and tests, then reached its usage limit; Claude finished the size table and the editor side. Merged `8a7f3a1`, editor side `be73a37` |
| M-006 | not assigned | - | M-004 | `runtime/net/**`, its tests, `docs/NETWORK_PROTOCOL.md` | M-002 | Codec, loopback, fuzzing | Planned |

Baseline (code of `ef0d3f1`, Windows, private PCSX2 instance, NTSC): desktop build without
warnings, `ctest` 4/4, benchmark-checker tests 9/9, four PS2Build variants without warnings, 30
emulator checks passed. Orca workspace names are those `worker-start` creates.

Resource limit (2026-12-14): with two workers building, `C:` fell to 0.2 GB free and Windows ran
short of commit memory, which broke one test run. It recovered to 5 GB once they closed. Run one
worker at a time until the page file has more room, and keep workers out of WSL: M-003's
cross-check there started about 30 compilers at once.

Risks: `C:` has little free space; the baseline emulator suite cannot certify console timing;
nothing from this phase is hardware-tested.

## Release 0.1.0 (history)

## Workspaces

| Workspace | Branch | Owner | Purpose |
|---|---|---|---|
| `ps2game-engine` | `ps2game-engine` | Claude | Integration, contracts, editor |
| `codex-ps2-runtime` | `codex-ps2-runtime` | Worker | PS2 native runtime |
| `codex-ps2-audio` | `codex-ps2-audio` | Worker | PS2 audio backend |

## Tasks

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

## Failing workers

When a Codex worker fails or stalls (usage limit, crash), stop it and start a Claude worker in
the same worktree with a spec saying what is committed, merged and unfinished (user decision,
2026-12-14).

## Integration rules

Claude reviews the diff, rebuilds and retests before merging a worker branch. Nothing merges
unreviewed. `docs/REFERENCE_RESEARCH.md` is assembled by Claude from the two research files.

## Blockers

- Physical PS2 testing needs the user.
