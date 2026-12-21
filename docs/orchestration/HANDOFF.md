# Handoff

How to continue Mercury Engine with no other knowledge. Rules: [`AGENTS.md`](../../AGENTS.md)
("Persistent orchestration memory"). Last written 2026-12-16.

## 1. Get there

- Work in `E:/orca/workspaces/ps2game-engine/ps2game-engine`, branch `mercury/integration`.
  `E:/orca/ps2game-engine` is the root checkout on `master`; it does not have these records and
  holds the user's untracked files. Leave it alone.
- Git Bash may have `MSYS_NO_PATHCONV=1` set. Give `git`, `cmake` and other native programs
  `E:/...` paths, not `/e/...`.
- Read this file, [STATUS.md](STATUS.md), [TASKS.md](TASKS.md), [BLOCKERS.md](BLOCKERS.md).
- Run `node tools/orchestration/check.mjs`. Where it disagrees with the records, the repository
  is right: fix the record first.

## 2. Next step

**M-006 is done.** The reviewed codec, loopback and both directed additions are integrated
in `bd2a9ad`. CTest and the offline PS2 symbol check passed R-017.
M-015 is settled in [the network protocol](../NETWORK_PROTOCOL.md) with evidence R-010.

**M-007:** Orca dispatch `ctx_7d47103605cc` reported PAK 6 candidate `1a1deff` and host
evidence R-014. Independent review R-018 found a CLI export compatibility gap and missing
validation for understated module masks. Orca retry `ctx_b5a2feb5cd57` finished both fixes at
`0b08838`, merged as `3596e95`. M-007 is accepted. The editor build, CTest and all
37 combined private PCSX2 checks passed (R-026, R-033).

**M-013:** the standalone probe passed in the private PCSX2 instance. Builds and measured
EE/IOP costs are R-013 and R-021. The [retail test instructions](../HARDWARE_VALIDATION.md#ethernet-diagnostic-m-013)
and host harness are verified in R-022. Hardware gate B-001 stays pending. The private emulator
was released after the PAK 6 integration suite.

**M-018 is done.** The coordinator addressed both findings from M-019. Windows, Linux
under WSL2 and Windows MSYS2 checks passed R-023.

**M-020 is done.** The reviewed retry, confirmation and expiry logic passed integration CTest
and a fresh two-client UDP smoke (R-032). The session layer is available for M-012.

Orca dispatch `ctx_24c025d8731d` reported [M-008](tasks/M-008-brief.md) at `d34967d`,
with exact replay trace agreement (R-034). Independent review R-036 completed.
M-008 merged as `bd8ae5d` and is done. Candidate private PCSX2 render and platformer
checks passed R-038 and the integrated editor and all 24 host tests passed R-039.

**M-009 and M-010 are done** (R-045, R-046).
The full emulator suite is deferred to the end of the phase, a release, or a change to
rendering, boot, streaming or memory; record a targeted run as such.

**M-011 is done** (R-044). The M-025 fixtures are merged (R-047).

**M-027 is done** (R-048).

**M-014 is done** (R-051): merged, full emulator suite passed, docs and website updated for the
M-009 to M-014 batch.

**P1 is closed** (R-055: full suite and benchmark gate passed). P2 is broken into M-032 to M-039.

**M-032 is done** (R-056). **M-033 is done** (R-057: PAK 8, full suite passed, 41 steps).
**M-034 is done** (R-058). **M-035 is done** (R-059: PAK 9, save cap 2048).
**M-036 and M-039 are done** (R-060).
**M-037 is done** (R-061: skeletal animation, PAK 10, full emulator suite).
**M-038 is done** (R-062: mixer and voice priority, targeted emulator checks). It has not been
heard: the user runs `samples/listening`.
**M-041 is done** (R-063: loops, handles, music fades). It has not been heard either.
**M-040 is done** (R-064: clip events, joint attachments, root motion, PAK 11, full suite 46
steps).
**M-042 is done** (R-065: the Scene view gizmo can be dragged).
**M-043 is done** (R-066: models with several textures).
**M-044 is done** (R-067: world sectors, PAK 12). Read D-029: what reads while frames go on
is checked from a disc image too.
**M-045 is done** and **P2 is closed** (R-068: full suite 49 steps, benchmarks, PAK 13).
**M-046 is done** (R-069: vehicles, tracks, chase camera, PAK 14; D-032).
**M-047 is done** (R-070: racing template, on the website; D-033).
**M-048 is done** (R-071: PS2 network client, contract C23, PCSX2 only; D-034).
**M-049 is done** (R-072: prediction, interpolation, lag compensation, four players, wire 2.0;
D-035).
**M-050 is done** (R-073: co-op role-playing over the network, contract C24; D-036).
**M-051 is done** (R-074: long and hostile network runs; D-037).
**M-052 is done** (R-075: the music reader runs below the ROM's file server; D-038). Its full
suite (52/52) ran on the code that is merged, so it is P3's phase-end suite.
**M-055 is done** (R-076: match lifecycle, lobby, server configuration; D-039; arena fingerprint
MERCURY-FPS-2). **Running now:** M-056 (network racing; brief `tasks/M-056-brief.md`; one Claude worker). On its
report: review, merge, build, CTest, ASan, hostile, `network.mjs` (race case), contracts from its
report, record. **M-057 is done** (R-077: server export and editor network playtest for arena and co-op; racing
export to be added after M-056 merges). M-053 (prediction replay cost) and M-054
(console receives nothing for seconds; repeat it first with the new reader priority) are
follow-ups of P3.
Disk on `E:` had 16 GB free on 2026-12-17, after the compiled output of the worktrees for M-040,
M-043 to M-050 was deleted with the user's permission (`build` and `build-asan`; logs, emulator
run folders and `runtime/ps2/build` kept). That permission covered those worktrees only:
`mercury-netstress` and later ones need asking again. A PowerShell script for the deletion hung;
a Git Bash loop did it in minutes.
Note for netplay: a two-player headless server disables sectors far from its own view (C20 as
built).

**M-012 is done** (R-049).

**M-024 is done** (R-043).

The verified PAK 6 runtime passed all 11 benchmark scenes (R-035). Logs and candidate
JSON are in `build/pak6-benchmarks/`. The private PCSX2 instance is stopped.

## 3. Starting a worker

- Orca run `run_851f81da7626`. CLI: `"$ORCA_CLI_COMMAND"`; load the guide with
  `"$ORCA_CLI_COMMAND" skills get orchestration`. If this session is not bound to the run:
  `orchestration run-use --id run_851f81da7626`.
- `orchestration task-create --environment local --run <run> --spec-file <brief>`, then
  `orchestration worker-start --environment local --run <run> --task <id> --agent <codex|claude>
  --worktree new-child --base-branch <base> --name <name> --setup skip`. Orca can wake the
  coordinator with the worker's report.
- Workers in new worktrees must avoid PCSX2 MCP unless the local proxy is verified (B-004).
  Work through the private instance scripts. Check liveness before reassigning a failing worker.
- Serialize resource-heavy builds. Ubuntu WSL passed a focused build and test (R-020).
- Provider choice follows the table in `AGENTS.md` (D-018). Codex hit its weekly limit (B-006):
  start none before 2026-12-22T00:38Z, then try one.
- Use default configured models for unassigned work. For a user-requested same-model retry,
  retain the last admitted model and effort from `orchestration worker-show`.

## 4. Build and test

From the integration worktree:

```powershell
$env:TEMP = $env:TMP = "$PWD\build\tmp"
& 'C:\Program Files\CMake\bin\cmake.exe' -S . -B build
& 'C:\Program Files\CMake\bin\cmake.exe' --build build --config Release --parallel 2
& 'C:\Program Files\CMake\bin\ctest.exe' --test-dir build -C Release --output-on-failure
```

Emulator suite (private instance set up and stopped; about 30 minutes; give a new `-OutDir`,
its logs are UTF-16):

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests/emulator/suite.ps1 -OutDir runtime/ps2/build/<new> `
  -Cook build\Release\p2cook.exe -Editor build\editor\Release\mercury-engine.exe
```

Record what ran, and what did not, in [TEST_RESULTS.md](TEST_RESULTS.md).

Resume baseline outputs: `build/resume-baseline/` (MSVC and CTest) and
`runtime/ps2/build/resume-baseline/` (combined PS2/PCSX2 suite). Baseline code is `4511aa2`.

## 5. Unfinished work

The baseline and its resumed tail passed R-025. PAK 6 passed R-033.
Both earlier same-model retries, M-020 and M-008 are complete. No task is part done.
All branches and worktrees are listed in [WORKERS.md](WORKERS.md).

## 6. Waiting for the user

- Console test (H-001): `node tools/hardware/package.mjs`, then its `CHECKLIST.md`, starting with
  `P2EDIAG`.
- Disk space or page file on `C:` (B-002).
- Authorization to push: the user said on 2026-12-18 (Claude week at 94%) to finish what matters for
  P4 and P5, then push to GitHub and make a release when Claude is nearly out. Release 0.2.0 was
  pushed (fast-forward of `main`, tag `v0.2.0`, the CI makes the draft, then published) on that
  authorization. Anything after it needs the user again.
- Listen to `samples/listening` in desktop Play and PCSX2 and report what differed from its README.
- Also welcome: play in PCSX2 with a pad and sound, and try the macOS and Linux downloads.

## Never without the user

Push, pull request, release, license change, destructive migration, major scope change. Never use
the shared PCSX2 or kill it by name. Never delete a worktree or branch or discard changes.

## Takeover by Codex (written 2026-12-18, Claude week 94% used)

Read `~/.local/share/fuel-gauge/latest.json` first. Codex is at 0%: it coordinates from here when
Claude is out, and workers should be Codex (D-018; `--agent codex`, gpt-6.2-sol medium). Do not
start Claude workers while its week is above 80%.

1. **M-056 (network racing) is nearly done** in worktree `E:/orca/workspaces/ps2game-engine/mercury-netrace`,
   branch `johnson-cooper/mercury-netrace` (base `fd63d84`), Claude dispatch `ctx_f29e6d293702`,
   task `task_de682ff52787`. It was running the full suite (`runtime/ps2/build/suite-m056`, about an
   hour) because `runtime/common` changed. Its report is `tasks/M-056-progress.md` in that branch.
   Then: wait for its `worker_done`, or read its progress file; review the diff (no address of this
   computer, vehicle step unchanged, fingerprint `MERCURY-RACE-1`, kind 10); merge; MSVC Release no
   warnings, CTest (48), ASan (build-asan, PATH to the MSVC `bin/Hostx64/x64`), `hostile.mjs
   --game racing`, `P2E_NETWORK_ONLY=race node tests/emulator/network.mjs ...`; read the suite logs
   with `build/tmp/scan_logs.py` (expected failures only: diag damaged, disc retry/unreadable, enemy
   failures=0, sectors damaged); contract C25 and the other text from its progress file; GENRE_SUPPORT
   line 14 (racing network: done); R-077, D-040, TASKS, ROADMAP, WORKERS, STATUS, CHANGELOG, KNOWN_ISSUES,
   README. If Claude is gone and its worker never reports, take the branch as it is.
2. **M-057** (server export and multi-client playtest, planned): write its brief, then a Codex worker.
3. Then M-053 (prediction replay cost on the console) and M-054 (console receives nothing for
   seconds; repeat first with reader priority 120), then the editor authoring tasks of P4
   (material/animation inspector, collision/navigation tools, network replication inspector), then P5.
4. Console tests (M-013, H-001) stay pending for the user.
5. Method that works here: `docs/TESTING.md`; targeted emulator tests per change, the full suite
   only at a phase end or for broad changes (user preference).

## User decisions of 2026-12-18 (after release 0.2.0)

- **Use Claude until it runs out.** This overrides the Fuel Gauge advice of no new work above 80%.
  Claude keeps coordinating and may start Claude workers while it has usage; when it is out
  (a usage-limit message, or `latest.json` at 100% for the week), Codex takes over from these records.
- **Codex workers are `--agent codex --model gpt-6.2-sol --effort medium`**, including every worker
  Codex's coordinator spawns. Do not raise the effort without the user.
- **One more push and release is authorized**, before both providers' weekly usage is gone: when
  both are nearly out (the lower one under about 5% left, or the user says so), merge what is done
  and validated, set the version (0.3.0 if P4 features were added, else 0.2.1), CHANGELOG, records,
  push `mercury/integration` to `main` as a fast-forward, tag `v*`, wait for the CI draft, check the
  archives, publish with honest notes (PCSX2 only, nothing on a console). Nothing else is pushed
  without the user: no force, no other branches.

## Release 0.2 state (2026-12-18)

`main` and tag `v0.2.0` are on GitHub (commit `5c238f8`). The CI of the tag **failed** on Linux, macOS
and the sanitizer job (one test, `core.collision`, line 685; Windows passes), so the CI's release job
was skipped and **no GitHub release exists for 0.2.0** (0.1.0 is still the latest). M-058 (Codex
worker, `mercury-linuxcollide`) fixes it. When it is merged: run CTest, push `mercury/integration` to
`main` (fast-forward), wait for CI on `main` to pass on all jobs, then set the version 0.2.1, CHANGELOG
heading, tag `v0.2.1`, push the tag, wait for the draft, check the archives (win64 zip, Linux and
Darwin tar.gz, TinyCC source), publish with notes. Do not move or delete `v0.2.0`; say in the notes that
0.2.0 had no release. This is covered by the user's authorization of 2026-12-18 above.

## State after release 0.2.1 (2026-12-18)

**Release 0.2.1 is published** on GitHub (tag `v0.2.1` on `3165b7e`; CI green on all five jobs; the
Windows, Linux, macOS archives and TinyCC source attached). `main` on GitHub is `3165b7e`;
`mercury/integration` is ahead by M-056 (network racing, R-079, contract C25, D-040) and its records.
The CHANGELOG has an "Unreleased" section for it. The earlier "Release 0.2 state" section above is
history: M-058 is done and 0.2.0 stays tagged without a release.

Next: before the next release run `tests/emulator/suite.ps1` once on the integration branch
(`runtime/common` changed in M-056; about an hour; new `-OutDir`; machine otherwise idle, as the
worker's run failed three steps under low memory), add racing to the server export (M-057 covers
arena and co-op), then M-053 (replay cost, now 0.5 ms for racing, up to 14 ms for the arena),
M-054, the editor authoring tasks, P5. 0.2.0 and 0.2.1 were the first release (0.2.0 was never published). The user's authorization of
another push and release before both providers run out (see "User decisions of 2026-12-18") is
still **unused**: use it for the next one, on the conditions stated there.

**Done (2026-12-18):** the full emulator suite on the merged branch passed 53/53 (R-080,
`runtime/ps2/build/suite-merge056`). Nothing is running. Codex's 5-hour window was at 86% and
resets at 07:06Z: start Codex workers after that.

**Briefs ready for Codex workers (start when Codex's 5-hour window has room):** M-053 with M-054
(`tasks/M-053-brief.md`, Orca task `task_df5ed2416a77`) and M-059 (`tasks/M-059-brief.md`, Orca task
`task_959819d2564d`), each `--agent codex --model gpt-6.2-sol --effort medium --worktree new-child
--base-branch mercury/integration`, `--parallel 2` builds, registered in WORKERS/STATUS when started.

**Started 2026-12-18 07:22Z:** M-053 with M-054 (`mercury-consolenet`, dispatch `ctx_bc6c65dd44b8`) and
M-059 (`mercury-raceexport`, dispatch `ctx_7b1b9520bb5c`), Codex sol medium. On each report: review,
merge, build (`--parallel 2`), CTest, ASan, the checks in its brief, record (R-081, R-082, D-041),
then consider the next release under the user's standing authorization.

**2026-12-18 09:06Z:** the M-053/M-054 Codex worker (dispatch `ctx_bc6c65dd44b8`, worktree
`mercury-consolenet`, WIP commits up to `6083dbd`, one uncommitted file `tests/emulator/network.mjs`) hit
Codex's 5-hour limit (91%, resets 12:23Z; week 28%). Orca resumes it by itself at 12:23Z. If it is still
stopped afterwards: `orchestration worker-stop --dispatch ctx_bc6c65dd44b8`, commit the uncommitted file as
`WIP M-053: ...` in its worktree, then `worker-start --task task_df5ed2416a77 --retry-of ctx_bc6c65dd44b8
--agent codex --model gpt-6.2-sol --effort medium` (or Claude if Codex stays out and Claude has usage).
Claude: week 96%, 5-hour 9%.

## State at release 0.3.0 (2026-12-18)

M-053 is done (R-082, D-041); M-054 is "not reproduced" (blocked, reopen on a console or a new run);
M-059 done (R-081). Release 0.3.0 (network racing, lifecycle, server export for arena, co-op and
racing, bounded replay) was pushed and published on the user's authorization of 2026-12-18 (the one
further push and release): `main` fast-forwarded, tag `v0.3.0`, CI draft checked, published. That
authorization is now **used**: a later push or release needs the user. Last full suite: R-080 (before
M-059 and M-053; both changed only tools, editor, `runtime/net` and `runtime/ps2/net`, whose checks
passed). Next, if usage remains (Codex week ~35%, Claude ~97%): the P4 editor authoring tools
(material and animation inspector, collision and navigation tools, network replication inspector),
streaming refinement, then P5; write each as a TASKS entry with a brief first.

## Authoring tools in progress (2026-12-18, user asked for P4 editor tools, then a release)

- Codex worker `ctx_0a4473d54af0` (sol, medium) builds M-060, M-061, M-062 in order in worktree
  `mercury-authoring`; brief `tasks/M-060-brief.md`; one commit per task; report in
  `tasks/M-060-progress.md`. Claude week is 98% used, so Claude only reviews, merges and releases.
- **Release authorised by the user (2026-12-18, "once finished can we do a new release?"):** push
  `mercury/integration` to `main` (fast-forward), wait for CI, tag `v0.4.0`, publish with notes
  as for 0.3.0. If Claude is out of usage first, Codex does the same steps after merging.
- Merge steps: review the diff, build (`--parallel 2`, no warnings), CTest, check.mjs, update TASKS,
  TEST_RESULTS, DECISIONS, STATUS, CHANGELOG ("0.4.0"), project VERSION 0.4.0.
- **M-060..M-062 merged (`f63a6a9`, R-083), version 0.4.0 committed.** Next: push `mercury/integration`
  to `main`, wait for CI, tag `v0.4.0`, publish the draft with notes from the CHANGELOG 0.4.0 section.
  Then the P4 streaming refinement and hardware matrix and P5 remain, to Codex sol medium workers.

## Release 0.4.0 done; website manual in progress (2026-12-18)

- **0.4.0 is published** (CI green, 4 assets). The release authorisation is used again; a later push
  or release needs the user.
- The user asked for a very large website manual: M-063, Codex worker `ctx_2c9b10ace6a6` (sol, medium),
  worktree `mercury-manual`, brief `tasks/M-063-brief.md`. Merge it on `mercury/integration` after
  review (build the site with `python tools/website/build.py`, CTest, check.mjs). The site publishes
  only when `main` is pushed (`.github/workflows/pages.yml`), which needs the user's approval.
- M-064 (save positions, script state and spawned entities, schema 3): Codex worker `ctx_6d2e6438b3b4`,
  worktree `mercury-savestate`, brief `tasks/M-064-brief.md`. On merge: add its proposed C26 to
  `docs/INTERFACE_CONTRACTS.md`, run a targeted PCSX2 save check, reconcile the "derive them from
  variables" text with M-063's website pages.
- 2026-12-18: Codex 5-hour limit hit (both workers, M-063 round 2 `ctx_ddef33e447c9` and M-064
  `ctx_6d2e6438b3b4`). Orca resumes them itself at 22:25Z. Do not start other Codex workers before then.
- **User decision 2026-12-18:** finish M-064 and M-063 round 2 with Claude (Codex dispatches stopped, same
  worktrees kept), and before Claude's week runs out push `mercury/integration` to `main` and publish a
  release (0.5.0, same procedure and `build/tmp/rel040.sh` as 0.4.0; the push also publishes the website
  through `pages.yml`). Claude week was 98% used at the start, so reserve enough for the release: when
  workers report, merge what is done, run the checks, and release. If Claude runs out before the
  release, Codex does it (the user authorised it).
- **Merged for 0.5.0 (2026-12-18):** M-063 rounds 1 and 2 (70-page manual) and M-064 (save schema 3, C26,
  D-042, R-085). Next: push `mercury/integration` to `main`, wait for CI and the Website workflow, tag
  `v0.5.0`, publish (`build/tmp/rel040.sh` with 0.5.0 and `notes-050.md`). After it the user's release
  authorisation is used again. Open: deepen the walkthroughs to 150+ lines and run the click-throughs the
  pages say were not run; rerun the PCSX2 save check; ASan on arena, rpg and racing; Codex workers
  can do these (sol medium) once its limit resets.
- **0.5.0 is published (2026-12-18).** `main` is `ed67922`, tag `v0.5.0`. GitHub had a connectivity
  outage: two pushes reported errors though they arrived, and CI jobs failed to clone a dependency
  (not a code failure); re-running the failed jobs passed. The release authorisation is used again.
  Next work: see the open items above (Codex, sol medium, after its limit resets 22:25Z).


## Release 0.6.0 (2026-12-19)

- **Published `v0.6.0`:** All 7 CI jobs passed (`desktop` Windows/Linux/macOS, `sanitizers`,
  `website`, `ps2`, `release`); `https://github.com/johnson-cooper/mercury-engine/releases/tag/v0.6.0`
  is published with 4 assets (`M-065`, `D-043`, `R-086`, commit `1f80d1a`).

## Release 0.6.1 (2026-12-19)

- **Published `v0.6.1`:** All 7 CI jobs passed (`50467391477`), published as Latest with 4 assets
  (`M-066`, `D-044`, `R-087`, commits `8652150` + `c89f49e`). Website run `50465819393` passed.

## Release 0.6.2 (2026-12-20)

- **Scope (`M-067` `e978468` + `M-068` `d1f33b8`, `C27`, `D-045`, `D-046`, `R-088`, `R-089`):**
  - Transient runtime UI bindings (`P2eUi`, `p2e_ui_*`, `{ui:<key>}`, left-anchored progress bars),
    non-destructive panel visibility (`p2e_set_visible`, `p2e_ui_set_panel_visible`), player input
    suppression (`p2e_set_player_control` + desktop FPS keyboard D-pad routing), menu focus
    restoration (`p2e_set_focus`, `p2e_ui_menu_update`, multi-column wrap, sprite highlight),
    256 persistent variables (`P2E_VARS = 256`) with Save Schema 4 trimmed-tail encoding (Schema
    1/2/3 backward compatible), and 14-skill RPG Global HUD sample (`samples/skills_hud/`).
  - Paragraph (multi-line) mode on `Text` components (`P2E_TEXT_MULTILINE` in PAK 14, `Add ->
    Paragraph`, multi-line Inspector text box, word wrap, alignment, up to 127 bytes on both
    built-in bitmap and TrueType fonts).
  - Viewport snapping (`Snap` toggle + `Grid...` popover for 3D position, rotation, scale, and 2D
    position with quick presets, `Ctrl` mid-drag temporary toggle, and `Snap selected now`).
- **Published `v0.6.2`:** All 7 tag CI jobs passed (`50569165474`), published as Latest with 4
  assets (`M-067` + `M-068`, `C27`, `D-045`, `D-046`, `R-088`, `R-089`, `HEAD f49ea01`).

## Release 0.6.3 (2026-12-20)

- **Scope (`M-069` `5d4a434`, `C28`, `D-047`, `R-090`):**
  - Expanded transient runtime UI capacities (`P2E_UI_BINDINGS = 256`, `P2E_UI_BARS = 32`,
    `P2E_UI_FOCUS_SLOTS = 16`, `#ifndef`-overridable; `P2E_VARS = 256` and
    `P2E_SCRIPT_STATE_BYTES = 64` strictly unchanged).
  - Replaced linear binding lookup with a fixed 512-bucket open-addressing hash index table
    (`<= 50%` load factor) using backward-shift deletion (zero tombstones) and an O(1) free-slot
    stack (`23,968` B total in scene arena; flat O(1) lookup at 64/128/256 bindings).
  - Added binding lifecycle APIs (`p2e_ui_remove_binding`, `p2e_ui_set_group`, `p2e_ui_clear_group`,
    `p2e_ui_has_binding`, `p2e_ui_binding_count`, `p2e_ui_unbind_bar`, `p2e_ui_clear_focus`, plus
    `*_id` variants) with automatic dot-prefix grouping, compact bar/focus arrays, and stale-entity
    guards.
- **Published `v0.6.3`:** All 7 tag CI jobs passed (`50575161163`), `main` CI (`50573718712`) and
  `Website` (`50573718748`) passed; published as Latest with 4 assets (`M-069`, `C28`, `D-047`,
  `R-090`, `HEAD d33a9bd`).

## Release 0.6.4 (2026-12-20)

- **Scope (`M-070` + `M-071`, `af9428e`, `D-048`, `R-091`):**
  - Editor multi-selection across Hierarchy (`Ctrl+Click`, `Shift+Click`, `Ctrl+A`, bulk drag-drop
    reparent/folder moves, bulk context menus, atomic undo/redo), Viewport (3D & 2D `Ctrl+Click`,
    `Shift+Click`, marquee box drag selection, 3D centroid group gizmo for Move/Rotate/Scale, 2D
    spacing-preserving multi-drag, multi-entity `Snap selected now`), Inspector (multi-selection
    batch panel with 3D/2D offset nudge, Enable/Disable, Hide/Show, batch Tag, Group, Duplicate,
    Delete), Assets, and Scenes panels.
  - PS2Build automatic EE ELF stripping (`mips64r5900el-ps2-elf-strip --strip-all`, ~76% smaller,
    `.p2e_pak` preserved) with dual stripped + unstripped ELF export (`GAME.ELF` +
    `GAME_UNSTRIPPED.ELF` in exported folders, `GAME.ELF` + `GAME_DBG.ELF` in ISO 9660 images,
    optional `--unstripped` in `p2cook export`, and both ELFs in CI `runtime-elf`).
- **Published `v0.6.4`:** All 7 tag CI jobs passed (`50730805138`), `main` CI (`50727578940`) and
  `Website` (`50727578929`) passed; published as Latest with 4 assets (`M-070` + `M-071`, `D-048`,
  `R-091`, `HEAD 0e544f5`).

## Release 0.6.5 (2026-12-21)

- **Scope (`M-072`, `718e545`, `D-049`, `R-092`):**
  - Viewport click-through cycling across overlapping sprites, text, and 3D meshes (`pickAll2D` /
    `pickAll3D`), preserving drag on already-selected underlying entities so overlapping items never
    steal selection.
  - Viewport toolbar **Lock** toggle (`Editor::selectionLocked`) and **Pick... / Sel** dropdown
    showing overlapping items under the last click plus a searchable entity list.
  - Fixed Inspector Text-box cross-entity copy bug and related ImGui widget ID/draft leaks across
    Inspector (`PushID` per 64-bit entity ID, scene path, sound asset ID), Game Data (stable record
    IDs + draft clearing on add/move/remove/undo/redo), Budget targets, and undo/redo.
- **Published `v0.6.5`:** All 7 tag CI jobs passed (`50750830159`), `main` CI (`50748269923`) and
  `Website` (`50748269926`) passed; published as Latest with 4 assets (`M-072`, `D-049`, `R-092`,
  `HEAD e5ecfe5`).

## Release 0.6.6 (2026-12-21)

- **Scope (`M-073`, `a4e6a28`, `D-050`, `R-093`):**
  - Fixed four stacked per-frame Viewport drag bottlenecks:
    1. `GlRenderer::prepare` caches by monotonic `Preview::pakRevision()` instead of byte-hashing
       all textures/meshes in `GAME.PAK` at 60 Hz.
    2. Live 2D dragging, 3D single/multi-entity gizmo transforms, and Inspector transform drags
       update `P2eWorld` transforms and bounds in place via `Preview::syncTransform(s)` +
       `p2e_world_transforms`, running one full recook on release.
    3. `analyzeBudget` is deferred while left mouse is held or any ImGui widget is active.
    4. `Editor::touchTransform(s)` preserves `cachedBrowserRevision` so dragging avoids recursive
       `assets/` + `scenes/` filesystem scans every frame.
  - Added a fast `gate` job to `.github/workflows/ci.yml` so atomic release pushes (`main` + `v*`
    tag on the same commit) skip the duplicate branch CI run while the tag run executes the full
    3-OS desktop + sanitizers + PS2Build + website + draft release pipeline once.
- **Authorized release `v0.6.6`:** pushing `mercury/integration:main` and tag `v0.6.6` atomically
  (`git push --atomic origin mercury/integration:main v0.6.6`), verifying the `main` CI `gate`
  skips cleanly, waiting for the single `v0.6.6` tag CI run (`assets == 4`) and `Website` deploy,
  and publishing release `v0.6.6`. Any further push or release afterwards requires new user
  authorization. Physical PS2 hardware remains pending.
