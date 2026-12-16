# M-011 versioned save schema and legacy migration

## Takeover by a Claude worker (D-018, 2026-12-15)

The Codex worker stopped at its usage limit part way through. Continue in this worktree; do not
restart or discard anything.

- Read `M-011-progress.md` (baseline and commands), then `git diff c5e4483 HEAD`.
- `abbf217` is a WIP commit of six uncommitted files. Nothing in it was built or tested: check
  it against C6 in `docs/INTERFACE_CONTRACTS.md` before relying on it.
- A genuine version 1 save written by the old runtime is in
  `../ps2game-engine/build/m011-integration/` (read only, record R-042).
- The coordinator runs the PCSX2 memory card cases. Do not edit the shared records; a
  `check.mjs` complaint about them is expected on this branch.

Read AGENTS.md, both Mercury specifications, C6, and the current storage tests. Implement
the C6 save envelope, version-1 import and mixed-copy recovery. Preserve the card
directory, file names, scene fallback, public legacy file helpers and existing save APIs.
Use bounded sequential serialization and validate lengths and checksum before mutating
game state. Preserve a recognizable newer version when saving. Check short writes,
readback, full or missing storage, existing valid copies and sequence wrap.

Own runtime/common/include/p2e/save.h, runtime/common/src/save.c, runtime/ps2/ee/card.c,
the save-specific parts of tests/unit/core/test_gameplay.cpp, tests/emulator/{recovery.c,
saves.mjs} and the task report. Ask before editing any shared gameplay or world files.
Update read and DMA buffer bounds for exact 512-byte detection plus one trailing byte.
Keep PS2Build the console build system. Verify existing test paths and targeted old/new
save fixtures locally, reserving full combined tests for the coordinator. No PCSX2 MCP,
WSL or full parallel builds. Provide exact commands and measured memory additions.

Commit your implementation and M-011-progress.md to this task worktree and report via
Orca worker_done. Preserve the branch and worktree.
