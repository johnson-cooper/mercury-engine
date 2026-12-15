# M-009 two actors with independent input commands

Read AGENTS.md, both specifications, C3/C5, and the M-008 split report. Use the exact
integration base supplied by the coordinator. Implement the first bounded two-actor
slice with the existing 2D controller. Keep FPS collision and movement outside your
file ownership while M-010 is under review.

Add a caller-owned scene actor set and fixed-step call for two 2D actors. Bind the
authored player as primary and use a separate eligible scene entity identified by
its stable ID as the second actor. Reuse the existing controller configuration for
the slice. Keep binding order explicit, reject duplicate or invalid entities,
and require rebind after world initialization or scene changes. Existing offline
callers keep their APIs, arena allocation and authored scene layouts.

Translate each tick's logical held inputs to independent button edges via each actor's
prior state. Validate tick and slot before using commands. Missing commands are neutral.
Preserve the authored player's existing camera, script, trigger, respawn and save
semantics. The second actor exercises movement and level collision. Gameplay rules
for replicated actors, 3D binding, configurable physical device mappings and network
serialization are later consumers of the same simulation boundary.

Allowed paths: runtime/common/src/{world,player2d,internal}.*, a new public
runtime/common/include/p2e/actors.h, new targeted tests plus minimal host test wiring,
and docs/orchestration/tasks/M-009-progress.md. Ask before editing gameplay.c,
fps.c, collision.c, public existing structs or package formats.

Prove exact legacy replay parity with the same compiler. Demonstrate two independently
commanded actors over a deterministic replay, different buttons/edges in the same tick,
missing/invalid/duplicate commands, failed bindings and two-unit capacity. Report bytes
of caller-owned storage and unchanged default world budget. No WSL, shared PCSX2 or
SDK changes. Commit in the isolated worktree and report through Orca worker_done.
