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

## Worktrees (2026-12-14)

| Path | Branch | Holds | State |
|---|---|---|---|
| `E:/orca/ps2game-engine` | `master` | Root checkout at the first specification | User's untracked files: both Mercury prompts, `orca_prompt.md`, `resume.txt`, `mercury-engine-icon.png`. Do not touch |
| `E:/orca/workspaces/ps2game-engine/ps2game-engine` | `mercury/integration` | Coordinator's workspace | Active |
| `E:/orca/workspaces/ps2game-engine/codex-ps2-runtime` | `mercury/ps2-features` | M-005 | Merged, clean. Untracked build outputs include the logs of R-005. Trusted by Codex: reuse it |
| `E:/orca/workspaces/ps2game-engine/mercury-fixtures` | `johnson-cooper/mercury-fixtures` | M-003 | Merged, clean |
| `E:/orca/workspaces/ps2game-engine/codex-ps2-audio` | `codex-ps2-audio` | 0.1.0 audio task T-005 | Merged, clean, unused |
| `E:/orca/workspaces/ps2game-engine/mercury-net-codec` | `johnson-cooper/mercury-net-codec` | M-006 | Merged as `bd2a9ad`; integration CTest passed R-017 |
| `E:/orca/workspaces/ps2game-engine/mercury-pak6` | `johnson-cooper/mercury-pak6` | M-007 | Merged `3596e95`, integration passed R-033 |
| `E:/orca/workspaces/ps2game-engine/mercury-world-split` | `johnson-cooper/mercury-world-split` | M-008 | Merged as `bd8ae5d`; integration passed R-038, R-039 |
| `E:/orca/workspaces/ps2game-engine/mercury-world-review` | `johnson-cooper/mercury-world-review` | M-022 | Review report `d50ba73` integrated as `17e3702` |
| `E:/orca/workspaces/ps2game-engine/mercury-actors` | `johnson-cooper/mercury-actors` | M-009 | Active, no emulator assigned |
| `E:/orca/workspaces/ps2game-engine/mercury-collision` | `johnson-cooper/mercury-collision` | M-010 | Original `fed192d` held; revision active in the same worktree |
| `E:/orca/workspaces/ps2game-engine/mercury-collision-review` | `johnson-cooper/mercury-collision-review` | M-023 | Report `a01d33f` recorded |
| `E:/orca/workspaces/ps2game-engine/mercury-actors-review` | `johnson-cooper/mercury-actors-review` | M-025 | Review and fixtures `71c2001` merged |
| `E:/orca/workspaces/ps2game-engine/mercury-headless-server` | `johnson-cooper/mercury-headless-server` | M-012 | Merged with its fixes, R-049 |
| `E:/orca/workspaces/ps2game-engine/mercury-server-review` | `johnson-cooper/mercury-server-review` | M-028 | Codex reviewer, task `task_9560a7db539f`, dispatch `ctx_3eecf139273c` |
| `E:/orca/workspaces/ps2game-engine/mercury-fps-cost` | `johnson-cooper/mercury-fps-cost` | M-027 | Merged `a349c89`, R-048 |
| `E:/orca/workspaces/ps2game-engine/mercury-glyph-atlas` | `johnson-cooper/mercury-glyph-atlas` | M-014 | Codex gpt-6.2-sol, task `task_7e4770390339`, dispatch `ctx_6433ba34adb9`, follow-up `ctx_9a1f261df3ec`; `835c3e8` returned (R-050), `e2c0115` merged |
| `E:/orca/workspaces/ps2game-engine/mercury-glyph-review` | `johnson-cooper/mercury-glyph-review` | M-031 | Claude reviewer, task `task_fa4d7343ecef`, dispatch `ctx_b80be489cbe0`; report `19a6a71` |
| `E:/orca/workspaces/ps2game-engine/mercury-net-lead` | `johnson-cooper/mercury-net-lead` | M-030 | Codex gpt-6.2-sol, task `task_95e46254acdf`, dispatch `ctx_0e7398866f9f`; merged `e846a9e`. Its build is at `E:/orca/mercury-M030-release` (196 MB, outside the worktree) |
| `E:/orca/workspaces/ps2game-engine/mercury-menus` | `johnson-cooper/mercury-menus` | M-029 | Codex gpt-6.2-sol, task `task_239d47510513`, dispatch `ctx_34248212493f`; merged `82f15de` |
| `E:/orca/workspaces/ps2game-engine/mercury-net-client` | `johnson-cooper/mercury-net-client` | M-026 | Codex gpt-6.2-sol, task `task_a2ffb70e1309`, dispatch `ctx_07733f6ad046` (stopped, usage limit); merged `5168320` |
| `E:/orca/workspaces/ps2game-engine/mercury-combat` | `johnson-cooper/mercury-combat` | M-032 | Claude sonnet-5-5, task `task_6858e314770c`, dispatch `ctx_d69f3bad9716`; merged `e388f3b` |
| `E:/orca/workspaces/ps2game-engine/mercury-nav` | `johnson-cooper/mercury-nav` | M-033 | Claude sonnet-5-5, task `task_1e5688f1712f`, dispatch `ctx_11c8fd7b4522`; merged `d61292c` |
| `E:/orca/workspaces/ps2game-engine/mercury-arena` | `johnson-cooper/mercury-arena` | M-034 | Codex gpt-6.2-sol, task `task_76942ae45bfa`, dispatch `ctx_d0fe712df93f`; merged `fda00e7` |
| `E:/orca/workspaces/ps2game-engine/mercury-story` | `johnson-cooper/mercury-story` | M-035 | Codex gpt-6.2-sol, task `task_13adce379804`, dispatch `ctx_73184b12be28` (stopped), then Claude `ctx_7b3c0209e7f1`; merged `ca9b766` |
| `E:/orca/workspaces/ps2game-engine/mercury-rpg` | `johnson-cooper/mercury-rpg` | M-036 | Claude sonnet-5-5, task `task_0106f6d541bf`, dispatch `ctx_447aaa98cbcd`; merged `4bc0c98` |
| `E:/orca/workspaces/ps2game-engine/mercury-arena-net` | `johnson-cooper/mercury-arena-net` | M-039 | Claude sonnet-5-5, task `task_d121c25cf4ae`, dispatch `ctx_73f9ed8000bd`; merged `93407e1` |
| `E:/orca/workspaces/ps2game-engine/mercury-anim` | `johnson-cooper/mercury-anim` | M-037 | Claude sonnet-5-5, task `task_88c96bb6df57`, dispatch `ctx_e9ce67ed0ec8`; merged `be93868` |
| `E:/orca/workspaces/ps2game-engine/mercury-audio` | `johnson-cooper/mercury-audio` | M-038 | Claude sonnet-5-5, task `task_27f0af91f6b3`, dispatch `ctx_02eab8040e36`; merged |
| `E:/orca/workspaces/ps2game-engine/mercury-loops` | `johnson-cooper/mercury-loops` | M-041 | Claude sonnet-5-5, task `task_fbe0363cdc37`, dispatch `ctx_9e9015c00d8b`; merged `529ff03` |
| `E:/orca/workspaces/ps2game-engine/mercury-anim-extras` | `johnson-cooper/mercury-anim-extras` | M-040 | Claude sonnet-5-5, task `task_cc20b989b594`, dispatch `ctx_c705bc7a69a6`; merged `8dfcbe9` |
| `E:/orca/workspaces/ps2game-engine/mercury-materials` | `johnson-cooper/mercury-materials` | M-043 | Claude sonnet-5-5, task `task_96efceee87c0`, dispatch `ctx_a9f9f4c34c5d`; merged `67afdf8` |
| `E:/orca/workspaces/ps2game-engine/mercury-sectors` | `johnson-cooper/mercury-sectors` | M-044 | Claude sonnet-5-5, task `task_0b1a95076df7`, dispatch `ctx_1c6e406db1e9`; merged `020d6a9` |
| `E:/orca/workspaces/ps2game-engine/mercury-effects` | `johnson-cooper/mercury-effects` | M-045 | Claude sonnet-5-5, task `task_8e9a7d5f58e8`, dispatch `ctx_b73ff941193b`; merged `8ae20ac` |
| `E:/orca/workspaces/ps2game-engine/mercury-vehicles` | `johnson-cooper/mercury-vehicles` | M-046 | Claude sonnet-5-5, task `task_091501ce5877`, dispatch `ctx_dd138e1a9ace`; merged `3a1e794` |
| `E:/orca/workspaces/ps2game-engine/mercury-racing` | `johnson-cooper/mercury-racing` | M-047 | Claude sonnet-5-5, task `task_a4e80176230f`, dispatch `ctx_ac9257bec627`; merged `37eb4cb` |
| `E:/orca/workspaces/ps2game-engine/mercury-ps2net` | `johnson-cooper/mercury-ps2net` | M-048 | Claude sonnet-5-5, task `task_0b4e2a5761cc`, dispatch `ctx_6036b1d3d5be`; merged `00ac1f8` |
| `E:/orca/workspaces/ps2game-engine/mercury-netfeel` | `johnson-cooper/mercury-netfeel` | M-049 | Claude sonnet-5-5, task `task_4d55104d97de`, dispatch `ctx_270d09dd468d`; merged `ab57937` |
| `E:/orca/workspaces/ps2game-engine/mercury-coop` | `johnson-cooper/mercury-coop` | M-050 | Claude sonnet-5-5, task `task_19f7f69e8a5a`, dispatch `ctx_76c34c4103cc`; merged |
| `E:/orca/workspaces/ps2game-engine/mercury-netstress` | `johnson-cooper/mercury-netstress` | M-051 | Claude sonnet-5-5, task `task_1a3612ee15f3`, dispatch `ctx_e12d6908b181`; merged |
| `E:/orca/workspaces/ps2game-engine/mercury-latephase` | `johnson-cooper/mercury-latephase` | M-052 | Claude sonnet-5-5, task `task_c6e3f66fa4a3`, dispatch `ctx_d25845cb2b73`; merged |
| `E:/orca/workspaces/ps2game-engine/mercury-lobby` | `johnson-cooper/mercury-lobby` | M-055 | Claude sonnet-5-5, task `task_7590582edbde`, dispatch `ctx_2208ef3ab834`; merged |
| `E:/orca/workspaces/ps2game-engine/mercury-netrace` | `johnson-cooper/mercury-netrace` | M-056 | Claude sonnet-5-5, task `task_de682ff52787`, dispatch `ctx_f29e6d293702`; merged |
| `E:/orca/workspaces/ps2game-engine/mercury-serverexport` | `johnson-cooper/mercury-serverexport` | M-057 | Codex gpt-6.2-sol medium, task `task_24af64afb9be`, dispatch `ctx_d840bb1ea933`; merged |
| `E:/orca/workspaces/ps2game-engine/mercury-linuxcollide` | `johnson-cooper/mercury-linuxcollide` | M-058 | Codex gpt-6.2-sol medium, task `task_2ae57b95ce3e`, dispatch `ctx_1b19c7223b76`; merged |
| `E:/orca/workspaces/ps2game-engine/mercury-consolenet` | `johnson-cooper/mercury-consolenet` | M-053, M-054 | Codex gpt-6.2-sol medium, task `task_df5ed2416a77`, dispatch `ctx_bc6c65dd44b8`; merged |
| `E:/orca/workspaces/ps2game-engine/mercury-raceexport` | `johnson-cooper/mercury-raceexport` | M-059 | Codex gpt-6.2-sol medium, task `task_959819d2564d`, dispatch `ctx_7b1b9520bb5c`; merged |
| `E:/orca/workspaces/ps2game-engine/mercury-save-v2` | `johnson-cooper/mercury-save-v2` | M-011 | Active, no emulator assigned |
| `E:/orca/workspaces/ps2game-engine/mercury-net-review` | `johnson-cooper/mercury-net-review` | M-016 | Reviewer reported. Report integrated as `40f829f` |
| `E:/orca/workspaces/ps2game-engine/mercury-pak6-review` | `johnson-cooper/mercury-pak6-review` | M-017 | Reviewer reported. Report integrated through `ac826a3` |
| `E:/orca/workspaces/ps2game-engine/mercury-udp-review` | `johnson-cooper/mercury-udp-review` | M-019 | Review complete, findings fixed in `027500b` |
| `E:/orca/workspaces/ps2game-engine/mercury-net-session` | `johnson-cooper/mercury-net-session` | M-020 | Merged `98efa54`, integration passed R-032 |
| `E:/orca/workspaces/ps2game-engine/mercury-net-session-review` | `johnson-cooper/mercury-net-session-review` | M-021 | Review report integrated as `2a49d2d` |

Stashes are shared by all worktrees: none.

2026-12-16, with the user's approval: compiled output, cooked packs, disc images and downloaded
dependencies were removed from `build/`, `build-asan/` and `runtime/ps2/build/` in every finished
worktree (99,242 files, 15.0 GB). Logs, reports, screenshots, source and `.emu/` were kept, as were
branches and worktrees. A finished worktree now needs a fresh build before anything runs from it.
The integration worktree and the running M-040 worktree were not touched.

## Branches without a worktree

| Branch | Holds | Integration |
|---|---|---|
| `mercury/ps2-diag` | M-002, tip `16d7f18` | Merged `e9d46ac` |
| `codex-ps2-runtime` | 0.1.0 tasks, tip `ded38e9` (T-013) | Merged |
| `ps2game-engine` | Same commit as `origin/main`, `9fc306f`: the published 0.1.0 | Do not move without approval |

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
| `E:/orca/workspaces/ps2game-engine/mercury-authoring` | `johnson-cooper/mercury-authoring` | M-060, M-061, M-062 | Codex gpt-6.2-sol medium, task `task_813fdcb52d21`, dispatch `ctx_0a4473d54af0`; merged `f63a6a9` |
| `E:/orca/workspaces/ps2game-engine/mercury-manual` | `johnson-cooper/mercury-manual` | M-063 | Codex gpt-6.2-sol medium, task `task_dc5f731dd549`, dispatch `ctx_2c9b10ace6a6`, round 2 `ctx_ddef33e447c9`; round 1 merged `7607b84`; round 2 `ctx_ddef33e447c9` stopped at the Codex limit; Claude takeover `ctx_79a2014b78c4` (2026-12-18, user's decision); merged `c422cc3` |
| `E:/orca/workspaces/ps2game-engine/mercury-savestate` | `johnson-cooper/mercury-savestate` | M-064 | Codex gpt-6.2-sol medium, task `task_bf0bc3ff3a6a`, dispatch `ctx_6d2e6438b3b4` stopped at the Codex limit; Claude takeover `ctx_6ec6b693b40c` (2026-12-18, user's decision); merged |
