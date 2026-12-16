# Handoff

How to continue Mercury Engine with no other knowledge. Rules: [`AGENTS.md`](../../AGENTS.md)
("Persistent orchestration memory"). Last written 2026-12-15.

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

**M-011 is done** (R-044). **M-009 fixtures:** the M-025 reviewer is adding them as
`ctx_f289098b93ef` in `mercury-actors-review`; merge when it reports.

**M-027 is done** (R-048).

**Also running:** review M-031 of M-014 (candidate `835c3e8`, branch
`johnson-cooper/mercury-glyph-atlas`, contract C9). When it is accepted: review against C9, merge, CTest, targeted PCSX2 text checks plus `compare.mjs` (the
renderer's inputs change).

**M-012 fixes:** the reviewer is fixing its four findings in `mercury-server-review`
(`ctx_d31171c9d891`); merge that branch, which contains M-012.
**M-012** was reported at `4784fda` (`mercury-headless-server`, 27/27 in the worker's tree) and
held for review M-028 (`ctx_3eecf139273c`, Codex, `mercury-server-review`). When it reports: fix
findings, merge, CTest, the offline symbol check, then update README, `DEVELOPMENT_STATUS.md`,
`TESTING.md` and the website. Decide there whether to task round-trip estimation (commands stop
applying at about 133 ms round trip, see the M-012 report).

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
- Provider choice follows the table in `AGENTS.md` (D-018). Codex reported it resets at
  2026-12-16T01:44Z; this is a report, not a promise. Try one Codex worker after that, not several.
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
Both earlier same-model retries, M-020 and M-008 are complete. M-009, M-010, M-011 and M-025
are open: see section 2.
All branches and worktrees are listed in [WORKERS.md](WORKERS.md).

## 6. Waiting for the user

- Console test (H-001): `node tools/hardware/package.mjs`, then its `CHECKLIST.md`, starting with
  `P2EDIAG`.
- Disk space or page file on `C:` (B-002).
- Authorization to push: nothing since release 0.1.0 is on GitHub.
- Also welcome: play in PCSX2 with a pad and sound, and try the macOS and Linux downloads.

## Never without the user

Push, pull request, release, license change, destructive migration, major scope change. Never use
the shared PCSX2 or kill it by name. Never delete a worktree or branch or discard changes.
