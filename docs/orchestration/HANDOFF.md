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
validation for understated module masks. Orca dispatch `ctx_3d4eb3209763` is addressing both.
The coordinator runs the editor build, CTest and combined suite against the reviewed candidate
once the baseline and the Ethernet probe release the private instance.

**M-013:** the standalone probe and harness are committed through `fad08a3`. Build evidence is R-013.
When the baseline releases the private emulator, run
`node tests/emulator/netprobe.mjs <host private IPv4> runtime/ps2/build/m013-probe`.
Compare the Ethernet/control logs for module, DHCP, socket and IOP costs. The installed PS2Build
packages have been verified with MCP. Hardware gate B-001 stays pending.

**M-018:** the desktop adapter is committed at `fc51e0e`. Focused native Windows and MSYS2
POSIX tests passed R-019. [Independent review](tasks/M-019-brief.md) is active as Orca
dispatch `ctx_a80a196550d8`.

After accepting M-007, dispatch the [M-008 world split](tasks/M-008-brief.md) from the verified
integration SHA. Preserve exact replay behavior. M-010 can start independently once PAK 6 is
accepted, when its query contract is agreed.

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

The resumed baseline was interrupted in MMCE after the disc check passed (R-020). The private
instance is stopped. Run M-013 now, then run the complete suite on the PAK 6 candidate in
`runtime/ps2/build/pak6-integration/`. M-007 follow-up and M-019 exited at the Codex usage limit.
Retry both in their original worktrees with the previously admitted GPT-6.2 Sol, high effort.
M-007 has uncommitted edits and M-019 has a committed progress report.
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
