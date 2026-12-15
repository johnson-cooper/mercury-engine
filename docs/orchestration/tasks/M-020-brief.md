# M-020 bounded UDP session handshake

Implement the session state machine for the existing Mercury 1.0 HELLO, WELCOME, REJECT,
READY and ACK_ONLY datagrams. Read AGENTS.md, both Mercury specifications, the network
contract and the existing network headers. Work from the commit that adds this brief.

Use caller-owned C99 state and a pool of at most 16 server slots. Use the existing codec
and receive window. The client matches the selected endpoint, outstanding nonce and
fingerprint before accepting a WELCOME. The server checks content before allocating a
slot. Duplicate HELLO resends the cached reply without resetting state. Bind each slot
to endpoint and nonzero session ID. A valid READY establishes the session; another READY
can be acknowledged without creating another slot. ACK_ONLY does not elicit a response.
Reject a second attempt from an endpoint that already owns a live slot and has a different
nonce, and expire pending attempts and idle sessions with bounded deadlines. Never reuse
an active session ID. All timers receive caller-supplied monotonic time.

Make retries bounded and paced. Require acknowledgment of an actually sent READY before
the client declares success. Reject stale, duplicate and half-range ambiguous traffic per
the wire contract. Keep traffic on in-process/test loopback. The session code does not
open sockets, trust gameplay input, authenticate public connections or run simulation.

Authorized paths: a new header under runtime/net/include/p2e and new session C sources
under runtime/net/src, focused tests under tests/unit/net, minimal host-only CMake wiring
and this task's progress report. Keep runtime and editor links offline. Verify successful
handshake, mismatched content, wrong endpoint/session/nonce, lost replies, retries,
expiry, capacity, duplicate traffic and unchanged state on rejected input. Report object
sizes and exact strict compiler and test commands. Avoid WSL, shared PCSX2 and a full build.
Commit work in the task worktree and report via Orca worker_done. Preserve branch and worktree.
