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

**M-006: integrate the packet codec and loopback.** Orca dispatch `ctx_f8938d64aa5c` reported
candidate `07b6304` and focused checks R-012. The independent review is running in
Orca dispatch `ctx_d6e31d5e701e`. Run integration checks once findings are addressed.
M-015 is settled in [the network protocol](../NETWORK_PROTOCOL.md) with evidence R-010.

**M-007:** Orca dispatch `ctx_7d47103605cc` is implementing
[the PAK 6 brief](tasks/M-007-brief.md) from `12ad884`. The format is agreed in
docs/INTERFACE_CONTRACTS.md. Obtain independent review before accepting the task. The
coordinator runs the combined suite against PAK 6.

**M-013:** the coordinator is implementing a standalone PS2Build probe under
`runtime/ps2/netprobe/`. The uncommitted harness is `tests/emulator/netprobe.mjs`. Diagnostic
build and private emulator logs will go in `runtime/ps2/build/m013-probe/`. The installed PS2Build packages have been verified with
MCP. The private PCSX2 instance is still reserved for the baseline suite. Hardware gate B-001
stays pending.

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
- Serialize resource-heavy builds. The previous WSL failure is still unverified (B-002/B-005).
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

The resume PCSX2 suite is active. Desktop baseline passed (R-011). M-006, M-007 and M-013 are active.
All branches and worktrees are listed in [WORKERS.md](WORKERS.md).

## 6. Waiting for the user

- Console test (H-001): `node tools/hardware/package.mjs`, then its `CHECKLIST.md`, starting with
  `P2EDIAG`.
- Disk space or page file on `C:` (B-002).
- Authorization to push: nothing since release 0.1.0 is on GitHub.
- Also welcome: play in PCSX2 with a pad and sound; try the macOS and Linux downloads; check the
  WSL Ubuntu distro (B-005).

## Never without the user

Push, pull request, release, license change, destructive migration, major scope change. Never use
the shared PCSX2 or kill it by name. Never delete a worktree or branch or discard changes.
