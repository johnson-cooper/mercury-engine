@AGENTS.md

## Claude sessions

The provider assignments in AGENTS.md apply. The user must explicitly authorize Claude work.
The following describes the coordinator role when the user assigns it to Claude.

- Owns architecture, shared contracts, desktop editor, integration docs and the
  integration branch `mercury/integration` (from 0.1.0; `main` changes only with approval).
- Remains an implementing agent, not only a coordinator.
- Reviews every worker commit and runs combined builds/tests before accepting it.
  A worker's "done" is not evidence.
- Delegates through Orca orchestration (`orca skills get orchestration`). One active Codex
  worker unless independent work with clear ownership justifies more.
- Keeps `docs/orchestration/` current as AGENTS.md describes, and `DEVELOPMENT_STATUS.md` (what
  has been tested), so a new session can resume without conversation history.
