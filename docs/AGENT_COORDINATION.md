# Agent coordination

Committed files and Orca task mail are the source of truth. Worktrees do not see each
other's uncommitted changes.

## Workspaces

| Workspace | Branch | Owner | Purpose |
|---|---|---|---|
| `ps2game-engine` | `ps2game-engine` | Claude | Integration, contracts, editor |
| `codex-ps2-runtime` | (Orca-assigned) | Codex | PS2 research and native runtime |

## Tasks

| ID | Agent | Base | Scope / file ownership | Depends on | Acceptance | Status |
|---|---|---|---|---|---|---|
| T-000 | Claude | `3e287b1` | `tools/emulator/`, `tests/emulator/proxy_smoke.mjs`, MCP configs, coordination files | — | Proxy smoke test passes on an isolated instance | Done, tested |
| T-001 | Claude | T-000 | Editor/engine reference research, `docs/{ARCHITECTURE,EDITOR_ARCHITECTURE,ASSET_PIPELINE,INTERFACE_CONTRACTS,LICENSING,ROADMAP,TESTING}.md`, `docs/research/editor-references.md` | — | Stack justified, contracts committed | Done: contracts, editor slice, Build and Run, research and architecture documents |
| T-002 | Codex | T-000 | PS2 research; `runtime/ps2/`, `docs/{PS2_HARDWARE,MEMORY_BUDGETS,RENDERING_ARCHITECTURE,BUILD_SYSTEM,HARDWARE_VALIDATION}.md`, `docs/research/ps2-references.md` | T-000 | Minimal ELF built by PS2Build and booted in the isolated instance | Done; merged `5f070e4`, rebuilt and booted by Claude |
| T-003 | Codex | after `5f070e4` | PS2 backend for the cooked scene; `runtime/ps2/`, `tests/emulator/`, its docs | T-002 | Starter scene in PCSX2 matches the desktop Game view | Done; reviewed, merged `91f121a`, rebuilt and compared in PCSX2 by Claude |

## Integration rules

Claude reviews the diff, rebuilds and retests before merging a worker branch. Nothing merges
unreviewed. `docs/REFERENCE_RESEARCH.md` is assembled by Claude from the two research files.

## Blockers

- Physical PS2 testing needs the user.
