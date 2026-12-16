# M-039 Arena replication

Read AGENTS.md, contracts C14, C3/C5 and C11 in `docs/INTERFACE_CONTRACTS.md`,
`docs/NETWORK_PROTOCOL.md`, `docs/MULTIPLAYER.md`, `runtime/net/`, `tools/netplay/`,
`runtime/common/src/{world.c,fps.c}`, `samples/arena/scripts/arena.c`, `tests/unit/arena/` and
`tests/unit/net/`. Start from the integration commit named at dispatch.

Implement C14.

## Acceptance

- Codec tests for WORLD_SNAPSHOT: a golden vector, every bound, truncation and damaged fields.
- Runtime tests: two first-person actors move, collide, shoot and hurt each other from their own
  inputs; the existing actor, netgame and netplay tests pass unchanged.
- The arena's host and PCSX2 single-player result line is unchanged (`core.arena`,
  `tests/emulator/arena.mjs`), or you explain why it has to change.
- A loopback test in CTest: the server and two scripted clients play to the score limit, each
  client kills and is killed, with packet loss and delay; both clients' final scores and
  entity states equal the server's. Report snapshot bytes, the most entities in one, and server
  time per tick.
- The windowed client shows the arena with a remote player. Screenshots you have looked at, from
  both clients of one match, kept under `build/`.
- MSVC Release without warnings, full CTest, ASan, PS2Build link of the arena without warnings.
- `docs/NETWORK_PROTOCOL.md` and `docs/MULTIPLAYER.md` describe it.

## Ownership

`runtime/net/**`, `runtime/common/**` for the actor, script and view calls, `tools/netplay/**`,
`samples/arena/scripts/**`, `tools/asset_cooker/arena.cpp`, the netplay targets in
`CMakeLists.txt` and `editor/CMakeLists.txt`, `tests/unit/**` for this, the two documents above,
`docs/GAMEPLAY.md`, and `tasks/M-039-progress.md`. Stop and ask if C14 cannot be met as
written. A role-playing sample (M-036) is being built at the same time in another worktree: stay
out of `samples/rpg/` and the template list.

## Running things

Use only this worktree's private PCSX2 instance, only for the checks your change can affect.
Commit progress in steps as AGENTS.md says.
