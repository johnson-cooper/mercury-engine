# Rules for all agents (Claude and Codex)

`MERCURY_ENGINE_MASTER_PROMPT.md` is the authoritative specification, run as described in
`MERCURY_ORCA_ORCHESTRATION_PROMPT.md`. Read both, this file, `docs/AGENT_COORDINATION.md` and
`docs/INTERFACE_CONTRACTS.md` before working. `PS2_ENGINE_MASTER_PROMPT.md` is the 0.1.0
specification, kept for history.

## Non-negotiable

- PS2Build is the only PS2 build system. CMake is for desktop and host tools only.
- Retail PS2 hardware is the primary target (32 MiB EE, 4 MiB GS, 2 MiB IOP, 2 MiB SPU2).
  Never enlarge emulator memory or rely on emulator-only behaviour.
- The editor is a separate host application.
- No uncontrolled runtime allocations. Every capacity has a bound and a failure path.
- Never fabricate build, test, benchmark or hardware results. Emulator results are not
  hardware results. Hardware validation stays "pending" until run on a console.
- Reference repositories are read-only. Clone them outside this repo. Never commit, push
  or open pull requests against them. Record commit hash and license before reusing code.
- No copyrighted BIOS, game assets or Sony SDK material in git.
- Do not push or open pull requests without the user's authorization.

## Working method

- Work from the base commit named in your task. Stay inside your file ownership.
- Shared contracts change only through the integration authority (Claude). Propose changes
  by message; do not redesign them.
- Build and test before reporting. Commit logically related changes. Report commit hash,
  exact commands and actual results.
- Prefer measured performance over assumptions.

## Emulator: other projects are running PCSX2 on this machine

Read `docs/EMULATOR_INSTANCES.md`. In short:

- Only use this worktree's private instance:
  `node tools/emulator/pcsx2-instance.mjs setup|launch|stop|status`.
- Never launch the shared PCSX2 install, and never connect to ports 21512 or 28011.
- Never kill PCSX2 by process name (`taskkill /IM`, `Stop-Process -Name`). Use `stop`.
- Claude Code: use the `pcsx2-engine` MCP server, never `pcsx2`.
  Codex: the `pcsx2` server is already overridden to the proxy by `.codex/config.toml`.
