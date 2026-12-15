# M-019 independent review of desktop UDP transport

Review the M-018 commit `fc51e0e` from this isolated Codex worktree. Read AGENTS.md, the Mercury
master specification and the host transport contract in `runtime/net/include/p2e/udp.h`. Inspect
Windows and POSIX descriptor lifecycle, nonblocking/error mapping, real truncation behavior,
bound endpoints, output contracts, stack use and offline link exclusion.

Edit no source. If needed, run a local loopback test only, with build outputs inside this
worktree. Avoid WSL, PCSX2, external traffic and a full engine build. Commit
docs/orchestration/tasks/M-019-progress.md with reviewed SHA, findings and actual checks.
Report through Orca worker_done. Coordinator owns fixes and integration.
