# M-016 independent review of M-006

Review the implementation and tests from `fe80933..07b6304` in this repo. Read the full Mercury
master specification, AGENTS.md and the 1.0 wire contract in docs/NETWORK_PROTOCOL.md. Verify
candidate bytes, length and error handling, sequence wrap/ACK semantics, mutated-input test
coverage, queue behavior, portability and offline link exclusions. Include concrete line references,
severity and a safe reproduction through local tests for actionable findings. Review the contract
and implementation independently of the original author in this isolated checkout.

Inspect the candidate with Git. Build only a focused standalone test if needed, with its output
below this worktree's build directory. Avoid PCSX2/MCP, WSL, global changes and network traffic.
Edit no source. Record your review in docs/orchestration/tasks/M-016-progress.md, commit it on this
branch, and send worker_done with the evidence and reviewed SHA. A reviewed finding is a valid
deliverable. The coordinator will fix it and verify the resulting candidate before integration.
