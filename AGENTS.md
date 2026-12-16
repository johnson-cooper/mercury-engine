# Rules for all agents (Claude and Codex)

`MERCURY_ENGINE_MASTER_PROMPT.md` is the authoritative specification, run as described in
`MERCURY_ORCA_ORCHESTRATION_PROMPT.md`. Read both, this file, `docs/orchestration/HANDOFF.md` and
`docs/INTERFACE_CONTRACTS.md` before working. `PS2_ENGINE_MASTER_PROMPT.md` is the 0.1.0
specification, kept for history.

## Persistent orchestration memory

Any session can end without warning: usage or context limit, crash, interruption. Only what is in
the repository survives. Chat history, scratch folders, Orca mail and uncommitted files are not
memory. `docs/orchestration/` is:

| File | Holds |
|---|---|
| `HANDOFF.md` | The exact next step and how to take it |
| `STATUS.md` | Active milestone and state, and the commit the records are synced with |
| `ROADMAP.md` | The specification mapped to milestones |
| `TASKS.md` | Task IDs, priority, dependencies, agent, state, acceptance, evidence |
| `WORKERS.md` | Agents, branches, worktrees, changed files, integration state |
| `DECISIONS.md` | Choices, reasons, alternatives, trade-offs |
| `BLOCKERS.md` | Open problems and what was tried |
| `TEST_RESULTS.md` | What was built and tested, and what was not |
| `tasks/` | One brief per delegated task, with the worker's progress and report |

**Starting a session.** Read `HANDOFF.md`, `STATUS.md` and `TASKS.md`, then run
`node tools/orchestration/check.mjs`. Where records and repository disagree, the repository is
right: correct the record before anything else.

**Coordinator, while working.** Do not leave this for the end of the session.

- Before a task starts: it has a `TASKS.md` entry with acceptance criteria. A delegated task has
  its brief committed in `tasks/<ID>-brief.md` before the worker starts.
- After every meaningful change (commit, merge, test run, decision, new blocker, worker start or
  stop, change of plan): update the records it affects and commit them.
- Before a long run (suite, soak, benchmark): note its output folder in `HANDOFF.md`.
- `HANDOFF.md` always states the next concrete step and any unfinished work, with its location.
- Finish with `check.mjs` passing, after setting `Synced with code at` in `STATUS.md` to the last
  commit that changed code.

**Workers.** Do not edit the shared records; parallel edits conflict. Keep
`tasks/<ID>-progress.md` in your branch and commit it with each step: what is done, what is next,
what is uncommitted, how to check it. It ends as your report.

**Done** means the acceptance criteria are met and `TASKS.md` cites the record in
`TEST_RESULTS.md` that shows it. A worker saying so is not evidence.

**Unfinished work is kept.** Never delete a worktree or branch, reset, or discard uncommitted
changes unless the user asks. Commit work in progress as `WIP <ID>: ...` on its task branch,
never on the integration branch.

**Agent assignments** (user decision D-018, 2026-12-15; overrides earlier provider assignments).
These are operational settings, not changes to the specification.

| Situation | Coordinator | Implementation, debugging, tests, review |
|---|---|---|
| Both providers available | Claude: architecture, decomposition, hard problems, integration, QA | Codex workers preferred |
| Codex exhausted | Claude | Claude workers; move unfinished Codex tasks to them |
| Claude exhausted | Codex, from the current records | Codex workers |

- Do not keep launching workers on an exhausted provider. If availability cannot be determined,
  record that in `BLOCKERS.md` and use the provider confirmed to work.
- Never suspend development only because one provider is unavailable.
- Before replacing a worker: stop its dispatch so it cannot resume beside the replacement, keep
  its worktree and branch, and commit its uncommitted files as `WIP <ID>: ...`.
- Before Claude runs out, leave `HANDOFF.md` complete enough for Codex to take over.
- Use separate contexts for implementation and independent review.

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
- Shared contracts change only through the integration authority (the active coordinator). Propose changes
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
