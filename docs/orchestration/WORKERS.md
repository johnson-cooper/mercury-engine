# Workers, branches and worktrees

Update when a worker starts, stops or is merged, and when a branch or worktree appears. Nothing
listed here is deleted or reset without the user asking, merged or not.

Coordinator and integration authority: Claude (D-018). Orca run `run_851f81da7626`.
**Running now:** M-053 with M-054, Codex gpt-6.2-sol (medium), task `task_df5ed2416a77`, dispatch
`ctx_bc6c65dd44b8`, worktree `mercury-consolenet`; M-059 (merged). M-056, M-057 and M-058 are merged. M-032 to M-052 and M-055 are merged. M-035 was taken over from Codex dispatch
`ctx_73184b12be28` (weekly limit) by Claude dispatch `ctx_7b3c0209e7f1`.

M-012: Claude sonnet-5-5 (high), task `task_56451f9d5207`, dispatch `ctx_5c7aa8acb367`, branch
`johnson-cooper/mercury-headless-server`. M-009 fixtures: dispatch `ctx_f289098b93ef`.
M-009, M-010 and M-011 are merged.
M-027: Codex gpt-6.2-sol (medium), task `task_e570df94a3a7`, dispatch `ctx_823a268f6977`, branch
`johnson-cooper/mercury-fps-cost`.

## Takeover after Codex ran out (2026-12-15, UTC 2026-12-16 01:05)

| Task | Stopped Codex dispatch | Claude dispatch | Worktree | State handed over |
|---|---|---|---|---|
| M-009 | `ctx_ae57da055156` | none: coordinator verifies | `mercury-actors` | `33856d9`, clean |
| M-010 | `ctx_35bc4a52de3f` | `ctx_e72582284bed` (sonnet-5-5, high) | `mercury-collision` | WIP `5580e72`, takeover note `9b35ae0` |
| M-011 | `ctx_ef3871c17944` | `ctx_31bddfec0d44` (sonnet-5-5, high) | `mercury-save-v2` | WIP `abbf217`, takeover note `710ca8a` |
| M-025 | not started | `ctx_d9c1f19baff5` (sonnet-5-5, high) | `mercury-actors-review` | Reviews `33856d9` |

## Worktrees (updated 2026-12-19)

| Path | Branch | Holds | State |
|---|---|---|---|
| `E:/orca/ps2game-engine` | `master` | Root checkout at the first specification | User's untracked files: both Mercury prompts, `orca_prompt.md`, `resume.txt`, `mercury-engine-icon.png`. Do not touch |
| `E:/orca/workspaces/ps2game-engine/ps2game-engine` | `mercury/integration` | Coordinator's workspace | Active |

Stashes are shared by all worktrees: none.

2026-12-16, with the user's approval: compiled output, cooked packs, disc images and downloaded
dependencies were removed from `build/`, `build-asan/` and `runtime/ps2/build/` in every finished
worktree (99,242 files, 15.0 GB). Logs, reports, screenshots, source and `.emu/` were kept, as were
branches and worktrees. A finished worktree now needs a fresh build before anything runs from it.
The integration worktree and the running M-040 worktree were not touched.

2026-12-19, with the user's approval: all 53 finished worker and review worktrees under
`E:/orca/workspaces/ps2game-engine/` were removed via `orca worktree rm --force` (freeing ~22.4 GiB
on `E:`). All local Git branches were preserved (`--delete-branch` was not passed), the R-005
`m005suite/logs` directory from `codex-ps2-runtime` was copied to
`E:/orca/workspaces/ps2game-engine/ps2game-engine/runtime/ps2/build/m005suite/logs`, and both
`E:/orca/ps2game-engine` and `E:/orca/workspaces/ps2game-engine/ps2game-engine` were left intact.

## Branches without a worktree

| Branch | Holds | Integration |
|---|---|---|
| `mercury/ps2-diag` | M-002, tip `16d7f18` | Merged `e9d46ac` |
| `codex-ps2-runtime` | 0.1.0 tasks, tip `ded38e9` (T-013) | Merged |
| `ps2game-engine` | Same commit as `origin/main`, `9fc306f`: the published 0.1.0 | Do not move without approval |
| `mercury/ps2-features` | M-005 (formerly `codex-ps2-runtime`) | Merged, clean. R-005 `m005suite/logs` copied to integration |
| `johnson-cooper/mercury-fixtures` | M-003 | Merged, clean |
| `codex-ps2-audio` | 0.1.0 audio task T-005 | Merged, clean |
| `johnson-cooper/mercury-net-codec` | M-006 | Merged `bd2a9ad`; integration CTest passed R-017 |
| `johnson-cooper/mercury-pak6` | M-007 | Merged `3596e95`, integration passed R-033 |
| `johnson-cooper/mercury-world-split` | M-008 | Merged `bd8ae5d`; integration passed R-038, R-039 |
| `johnson-cooper/mercury-world-review` | M-022 | Review report `d50ba73` integrated as `17e3702` |
| `johnson-cooper/mercury-actors` | M-009 | Merged, clean |
| `johnson-cooper/mercury-collision` | M-010 | Merged, clean |
| `johnson-cooper/mercury-collision-review` | M-023 | Report `a01d33f` recorded |
| `johnson-cooper/mercury-actors-review` | M-025 | Review and fixtures `71c2001` merged |
| `johnson-cooper/mercury-headless-server` | M-012 | Merged with its fixes, R-049 |
| `johnson-cooper/mercury-server-review` | M-028 | Codex reviewer, task `task_9560a7db539f`, dispatch `ctx_3eecf139273c` |
| `johnson-cooper/mercury-fps-cost` | M-027 | Merged `a349c89`, R-048 |
| `johnson-cooper/mercury-glyph-atlas` | M-014 | `835c3e8` returned (R-050), `e2c0115` merged |
| `johnson-cooper/mercury-glyph-review` | M-031 | Report `19a6a71` (kept on branch, cited in `TASKS.md`) |
| `johnson-cooper/mercury-net-lead` | M-030 | Merged `e846a9e`. External build at `E:/orca/mercury-M030-release` |
| `johnson-cooper/mercury-menus` | M-029 | Merged `82f15de` |
| `johnson-cooper/mercury-net-client` | M-026 | Merged `5168320` |
| `johnson-cooper/mercury-combat` | M-032 | Merged `e388f3b` |
| `johnson-cooper/mercury-nav` | M-033 | Merged `d61292c` |
| `johnson-cooper/mercury-arena` | M-034 | Merged `fda00e7` |
| `johnson-cooper/mercury-story` | M-035 | Merged `ca9b766` |
| `johnson-cooper/mercury-rpg` | M-036 | Merged `4bc0c98` |
| `johnson-cooper/mercury-arena-net` | M-039 | Merged `93407e1` |
| `johnson-cooper/mercury-anim` | M-037 | Merged `be93868` |
| `johnson-cooper/mercury-audio` | M-038 | Merged |
| `johnson-cooper/mercury-loops` | M-041 | Merged `529ff03` |
| `johnson-cooper/mercury-anim-extras` | M-040 | Merged `8dfcbe9` |
| `johnson-cooper/mercury-materials` | M-043 | Merged `67afdf8` |
| `johnson-cooper/mercury-sectors` | M-044 | Merged `020d6a9` |
| `johnson-cooper/mercury-effects` | M-045 | Merged `8ae20ac` |
| `johnson-cooper/mercury-vehicles` | M-046 | Merged `3a1e794` |
| `johnson-cooper/mercury-racing` | M-047 | Merged `37eb4cb` |
| `johnson-cooper/mercury-ps2net` | M-048 | Merged `00ac1f8` |
| `johnson-cooper/mercury-netfeel` | M-049 | Merged `ab57937` |
| `johnson-cooper/mercury-coop` | M-050 | Merged |
| `johnson-cooper/mercury-netstress` | M-051 | Merged |
| `johnson-cooper/mercury-latephase` | M-052 | Merged |
| `johnson-cooper/mercury-lobby` | M-055 | Merged |
| `johnson-cooper/mercury-netrace` | M-056 | Merged |
| `johnson-cooper/mercury-serverexport` | M-057 | Merged |
| `johnson-cooper/mercury-linuxcollide` | M-058 | Merged |
| `johnson-cooper/mercury-consolenet` | M-053, M-054 | Merged |
| `johnson-cooper/mercury-raceexport` | M-059 | Merged |
| `johnson-cooper/mercury-save-v2` | M-011 | Merged |
| `johnson-cooper/mercury-net-review` | M-016 | Report integrated as `40f829f` |
| `johnson-cooper/mercury-pak6-review` | M-017 | Report integrated through `ac826a3` |
| `johnson-cooper/mercury-udp-review` | M-019 | Findings fixed in `027500b` |
| `johnson-cooper/mercury-net-session` | M-020 | Merged `98efa54`, integration passed R-032 |
| `johnson-cooper/mercury-net-session-review` | M-021 | Report integrated as `2a49d2d` |
| `johnson-cooper/mercury-authoring` | M-060, M-061, M-062 | Merged `f63a6a9` |
| `johnson-cooper/mercury-manual` | M-063 | Round 1 merged `7607b84`; Claude takeover merged `c422cc3` |
| `johnson-cooper/mercury-savestate` | M-064 | Claude takeover merged |

## Assignments of this phase

| Task | Agent | Orca task and dispatch | Branch and base | Result |
|---|---|---|---|---|
| A-01 | Claude worker (claude-sonnet-5-5, medium) | `task_1c287165a66a`, `ctx_dbb9f1f0d397` | read-only at `ef0d3f1` | Report; released |
| A-02 | Codex worker (gpt-6.3-astra, high) | `task_0166a31459fb`, `ctx_38cb60c54ecf` | read-only at `ef0d3f1` | Report; released |
| M-002 | Codex | `task_536ab30a1d2c`, `ctx_5260bb9b7761` | `mercury/ps2-diag`, from `df2b3c6` | Stopped by a provider safety check after committing its code; remainder committed by Claude; reviewed, merged `e9d46ac` |
| M-003 | Claude worker | `task_86d9cf5983e6`, `ctx_fabea6a53f0a` | `johnson-cooper/mercury-fixtures`, from `f412369` | Reviewed, merged `5724ff7` |
| M-005 | Codex (gpt-6.3-astra, high) | `task_7c690081e228`, `ctx_ccb4fd143b71` | `mercury/ps2-features`, from `703ad27` | Usage limit; stopped and released; remainder by Claude; reviewed, merged `8a7f3a1` |
| M-006 | Codex worker (gpt-6.3-astra, high) | `task_e6fd27cb7d41`, `ctx_f8938d64aa5c` | `johnson-cooper/mercury-net-codec`, from `fe80933` | Candidate `07b6304`. Changed `runtime/net/**`, `tests/unit/net/**`, CMakeLists.txt and worker report |
| M-006 follow-up | Same Codex context | `task_fb04a72ef42e`, `ctx_64b8e9e6d5bc` | `johnson-cooper/mercury-net-codec`, from `07b6304` | Directed tests `16561e9` passed and merged `bd2a9ad` |
| M-007 | Codex worker (gpt-6.3-astra, high) | `task_5e5515bb544a`, `ctx_7d47103605cc` | `johnson-cooper/mercury-pak6`, from `12ad884` | Candidate `1a1deff`. Format, loader, cooker, golden fixtures, host tests and task report |
| M-007 follow-up | Same Codex context | `task_52d828c769ca`, `ctx_3d4eb3209763` | `johnson-cooper/mercury-pak6`, from `1a1deff` | CLI ELF preflight and stronger required-module validation |
| M-016 | Codex reviewer (gpt-6.2-sol, high) | `task_d638b2cd50cf`, `ctx_d6e31d5e701e` | `johnson-cooper/mercury-net-review`, from `5beeb94` | Reviewed M-006 at `07b6304`, report commit `27bc2b7` |
| M-017 | Codex reviewer (gpt-6.2-sol, high) | `task_912c1f2b0729`, `ctx_2c4166691e26` | `johnson-cooper/mercury-pak6-review`, from `76d8687` | Reviewed M-007 at `1a1deff`, report commit `7582786` |
| M-019 | Codex reviewer (gpt-6.2-sol, high) | `task_51c106b491a3`, `ctx_a80a196550d8` | `johnson-cooper/mercury-udp-review`, from `339f1b3` | Reviewing M-018 at `fc51e0e` |
| M-007 retry | Codex (gpt-6.2-sol, high) | `task_52d828c769ca`, `ctx_b5a2feb5cd57` | `johnson-cooper/mercury-pak6` | Reported candidate `0b08838`, pending integration |
| M-019 retry | Codex (gpt-6.2-sol, high) | `task_51c106b491a3`, `ctx_4bac153207e7` | `johnson-cooper/mercury-udp-review` | Review report `727d1e4`; coordinator addressed findings |
| M-020 | Codex (gpt-6.3-astra, high) | `task_297f0d81e21b`, `ctx_d89086ab48c1` | `johnson-cooper/mercury-net-session`, from `c464479` | Candidate `1f0b84c` ready, tests R-027 |
| M-021 | Codex reviewer (gpt-6.2-sol, high) | `task_f2aba69dd432`, `ctx_b002f9a0f758` | `johnson-cooper/mercury-net-session-review`, from `e9f07f7` | Reviewed `1f0b84c`, report `e55b71e` |
| M-020 follow-up | Codex (gpt-6.3-astra, high) | `task_eabb8a3bac9d`, `ctx_954974f5594f` | `johnson-cooper/mercury-net-session` | ACK-head validation `6b74706`, merged `98efa54` |

## Files each changed

Runtime assignments: M-008 (GPT-6.3 Astra, high), task `task_175280ef1985`,
dispatch `ctx_24c025d8731d`, and M-010 (same settings), task `task_ac9e71c7e679`,
dispatch `ctx_e4b2f7d7a25e`. Both started at `bdd764e`. M-008 reported `d34967d`.
M-010 revision task `task_a53cf6428e6e`, dispatch `ctx_35bc4a52de3f`, uses the
same worktree and admission (GPT-6.3 Astra, high).
M-022 (GPT-6.2 Sol, high), task `task_c6f24a630251`, dispatch `ctx_b63287603aa3`,
started at `910d6f2`. File scopes are in the briefs.
M-023 (GPT-6.2 Sol, high), task `task_fccda5841ac8`, dispatch `ctx_ee8a61cf2343`,
started at `d0f805f` and reviews M-010 `fed192d`.
M-009 (GPT-6.3 Astra, high), task `task_b62c8a85a5ac`, dispatch `ctx_ae57da055156`,
started at `257ff02`.
M-011 (GPT-6.3 Astra, high), task `task_51b91a9447e5`, dispatch `ctx_ef3871c17944`,
started at `352d0e7`.

| Task | Commits | Paths |
|---|---|---|
| M-002 | `df2b3c6..16d7f18` | `runtime/ps2/` (`diag/`, `diag.yaml`, `ee/`, `iop/probe/`, `ps2.yaml`, `staged.yaml`), `tests/emulator/`, `tools/hardware/`, `docs/{AGENT_COORDINATION,BENCHMARKS,BUILD_SYSTEM,HARDWARE_VALIDATION,MEMORY_BUDGETS,TESTING}.md` |
| M-003 | `f412369..8bb2760` | `tests/unit/`, `tests/fixtures/`, `CMakeLists.txt`, `.gitattributes` |
| M-005 | `703ad27..cd40926` | `runtime/ps2/ee/`, `runtime/ps2/iop/`, `tests/emulator/`, `docs/{BUILD_SYSTEM,MEMORY_BUDGETS,TESTING}.md` |

The full list of any of them: `git diff --name-only <commits>`.
