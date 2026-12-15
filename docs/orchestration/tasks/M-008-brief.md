# M-008 independent simulation and rendering sources

Dispatch after M-007 is accepted. Use the exact then-current integration SHA as the base
of an isolated Codex worktree. Read AGENTS.md, the master specification, the interface
contract and the current world and replay code before editing.

Separate the shared `world.c` render pass (2D batching, text, view and mesh submission)
and 2D player controller into focused files. Keep scene lifetime and tick ordering in
`world.c`. Use the private runtime header only for cross-file calls needed by the split.
Preserve public headers, draw ordering, culling, input, state/event order, allocation, and
all cooked layouts. Move functions without logic rewrites or formatting churn. PS2 and
editor builds must pick up the relocated sources through their existing source paths.

Allowed paths: `runtime/common/src/{world,internal,render,player2d}.*`, the corresponding
host source list in `CMakeLists.txt`, and this task's progress report. Sort out any other
ownership need with the coordinator first. On the same compiler, compare step-by-step
state hashes from the existing host replay scenarios before and after the split. A
temporary trace instrumentation patch in ignored builds is enough, with exact commands in
your report. Run CTest or the targeted replay and headless tests, with no warnings.

Use PS2Build only for PS2. Avoid WSL and PCSX2. The coordinator runs emulator regression
and render comparisons. Preserve branch and worktree, commit the focused change and
`docs/orchestration/tasks/M-008-progress.md`, and report via Orca worker_done.
