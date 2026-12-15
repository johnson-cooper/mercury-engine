# M-017 independent review of M-007

Review the M-007 PAK 6 candidate `12ad884..1a1deff` in this repo. Read AGENTS.md, the Mercury
master specification, revised C1 in docs/INTERFACE_CONTRACTS.md and the worker progress report
at the candidate SHA. Work from this independent Orca checkout. The candidate is visible through
Git in the shared repository.

Inspect layout assertions, malformed and legacy input, module gating, stable ID lookup, hash
determinism, streamed PAK behavior, old saves, memory/budget preservation and fixture coverage.
Check the cooker and all runtime entry points touched by the change, including the PS2 loader.
Report actionable findings with severity, exact source references and a local unit check when
useful. Note which checks were performed and the reviewed commit.

Edit no engine source. Do not use PCSX2/MCP, a second full build, WSL or modify shared settings.
Commit docs/orchestration/tasks/M-017-progress.md in this worktree and report through Orca
worker_done. The coordinator owns fixes, editor/PS2Build/PCSX2 integration and final acceptance.
