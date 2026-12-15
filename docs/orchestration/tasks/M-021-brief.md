# M-021 independent handshake review

From this isolated checkout, review M-020 diff `c464479..1f0b84c` against the Mercury network
contract and task brief. Read AGENTS.md and the master specification. Verify exact handshake
state transitions, send acceptance, timeout and slot reuse, endpoint/nonce binding, ACK validity,
loss and duplicate handling, memory bounds, role direction checks and offline build isolation.

Edit no engine source. Use focused local tests only, with output in this worktree's build
directory. Avoid PCSX2, WSL and public network traffic. Commit a report at
docs/orchestration/tasks/M-021-progress.md with the reviewed SHA, actionable findings and
actual checks. Report through Orca worker_done. Preserve this branch and worktree.
