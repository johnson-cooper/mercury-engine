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
`0b08838`. The coordinator reviews and integrates that candidate after the baseline tail,
then runs the editor build, CTest and combined suite on the private instance.

**M-013:** the standalone probe passed in the private PCSX2 instance. Builds and measured
EE/IOP costs are R-013 and R-021. The [retail test instructions](../HARDWARE_VALIDATION.md#ethernet-diagnostic-m-013)
and host harness are verified in R-022. Hardware gate B-001 stays pending. The private emulator
was released and is ready for the PAK 6 integration suite.

**M-018 is done.** The coordinator addressed both findings from M-019. Windows, Linux
under WSL2 and Windows MSYS2 checks passed R-023.

**M-020:** dispatch the [bounded handshake brief](tasks/M-020-brief.md) from its introducing
commit while PAK 6 integration waits on the emulator. This is independent of the cooked
format and actor simulation and supplies the session layer for M-012.

After accepting M-007, dispatch the [M-008 world split](tasks/M-008-brief.md) from the verified
integration SHA. Preserve exact replay behavior. M-010 can start independently once PAK 6 is
accepted, using the C4 collision query contract in docs/INTERFACE_CONTRACTS.md.

## 3. Starting a worker

- Orca run `run_851f81da7626`. CLI: `"$ORCA_CLI_COMMAND"`; load the guide with
  `"$ORCA_CLI_COMMAND" skills get orchestration`. If this session is not bound to the run:
  `orchestration run-use --id run_851f81da7626`.
- `orchestration task-create --environment local --run <run> --spec-file <brief>`, then
  `orchestration worker-start --environment local --run <run> --task <id> --agent codex
  --worktree new-child --base-branch <base> --name <name> --setup skip`. Orca can wake the
  coordinator with the worker's report.
- Workers in new worktrees must avoid PCSX2 MCP unless the local proxy is verified (B-004).
  Work through the private instance scripts. Check liveness before reassigning a failing worker.
- Serialize resource-heavy builds. Ubuntu WSL passed a focused build and test (R-020).
- Do not pass `--model`; the user has not named one.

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

The resumed baseline was interrupted in MMCE after the disc check passed (R-020). The missing
baseline steps are running serially with logs in `runtime/ps2/build/resume-baseline-tail/`.
Next run the complete suite on the PAK 6 candidate in
`runtime/ps2/build/pak6-integration/`. Both same-model retries have finished.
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
