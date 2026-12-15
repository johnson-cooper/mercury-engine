# M-022 independent world split review

Review M-008 at `d34967d` against `bdd764e`. Read AGENTS.md, the master specification,
the M-008 brief and worker report. Check that renderer, controllers, transform calls and
scene/update ordering keep their earlier behavior, public API and cooked data unchanged.
Verify the host and PS2Build source manifests cover both extracted files. Inspect the
exact replay evidence and identify any behavior that it does not cover.

Edit no engine source. Focused local tests are allowed. Avoid PCSX2, WSL and heavy builds.
Record reviewed SHA, findings and checks in docs/orchestration/tasks/M-022-progress.md,
commit the report in this worktree and report through Orca worker_done.
