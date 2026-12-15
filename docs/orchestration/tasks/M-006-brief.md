# M-006 packet codec and in-process loopback

Use a separate Codex worktree on the integration snapshot whose commit introduced this brief.
Check HEAD, branch and cleanliness first. Read the Mercury master specification, AGENTS.md, the
source-layout contract in docs/INTERFACE_CONTRACTS.md and docs/NETWORK_PROTOCOL.md. The protocol
document is normative. Ask the coordinator about ambiguity before changing shared contracts.

Implement explicit C99 encoders and decoders for the five 1.0 message kinds, and the modular
sequence receive window and ACK query described in the protocol. The API uses caller-owned
storage, bounds all reads and writes, handles unaligned input and rejects noncanonical data.
Keep session policy, actual sockets and game-specific messages for later tasks.

Provide a fixed-capacity in-process datagram transport with two directed queues. Sending and
receiving use bounded memory, are nonblocking and report empty, full or undersized buffers
clearly. A failed send or short receive leaves existing queued messages available. Exercise
a HELLO/WELCOME/READY/ACK exchange through the queues. Keep the transport out of normal
offline PS2 exports and offline host link dependencies. A host test target can link it.

Authorized paths: runtime/net/**, tests/unit/net/**, and minimal host-only CMake wiring in
CMakeLists.txt. Test exact golden bytes, every kind, canonical rejection cases, unaligned
and truncated input, wrap and the 32-age boundaries, queue wrap/full behavior and a seeded
parser fuzz run. Use sanitizers if available. Verify that the default PS2 source lists do not
stage/link the new module. Avoid WSL and do not call PCSX2 MCP or run an emulator. Avoid a
concurrent full build while the coordinator's combined PS2 suite runs. A focused standalone
host build for these C sources is fine, or use host CMake with P2E_BUILD_EDITOR=OFF and a
single build job for the network tests. Put TEMP and TMP in this worktree's build directory.

Commit source and docs/orchestration/tasks/M-006-progress.md in this worktree. Record commands,
actual results, queue/pool sizes and remaining limitations. Finish through Orca worker_done.
Keep this branch and worktree. Do not merge, push, release or change other worktrees.
