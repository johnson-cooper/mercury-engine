# Blockers

Open problems that stop or limit work, with what has been tried. Product limitations that block
nothing are in [KNOWN_ISSUES.md](../../KNOWN_ISSUES.md). IDs are not reused.

## B-001 No console results
- Blocks: H-001, every "hardware-tested" claim, console timing gates, completing M-013.
- Tried: hardware package, checklist and `P2EDIAG` diagnostic program prepared (M-002).
- Needs: the user, a PS2; for networking also an Ethernet adapter or a model with a port.

## B-002 Little space on `C:` for two builds at once
- Symptom (2026-12-14): `C:` fell to 0.2 GB free as the page file grew; a test run failed with
  "Thread failed to start". About 5 GB free after the workers closed.
- Cause: two workers building, plus one compiling about 30 files at once under WSL (probable, not
  confirmed).
- Tried: one worker at a time, `TEMP`/`TMP` on `E:`, worker briefs forbid WSL. No failure since.
- Needs: more room on `C:` or the page file moved to `E:`.

## B-003 Two 3D collision defects (resolved by M-010, R-046)
- At the foot of a slope too steep to stand on, the walker sinks into the floor (-0.12 units at
  55 degrees, -0.05 at 60). Likely: `ground()` in `runtime/common/src/fps.c` takes the nearest hit,
  rejects its normal and never looks past it.
- A walker of radius 0.05 at speed 100 passes a 2 cm wall at 1/60 s from one side.
- Tried: M-010 candidate `fed192d` fixed both original cases, but R-041 found further
  failures in translated walls, downward support and shape casts. A revision is active.
- Plan: M-010.

## B-004 Codex may not load the PCSX2 override in a new worktree
- A new worktree is not trusted by Codex, so `.codex/config.toml` may be ignored and `pcsx2` would
  reach the shared emulator port.
- Workaround: reuse the trusted `codex-ps2-runtime` worktree; tell Codex to call no PCSX2 MCP tool.

## B-005 WSL Ubuntu root mounted read-only (resolved for focused builds)
- During 0.1.0 a full `C:` left the distro mounted read-only.
- In R-020 the distro reported a read-write root mount and passed the sanitized UDP build
  and test. A full Linux engine build after P0 remains unverified.

## B-006 Codex usage limit
- Symptom (2026-12-15): all running Codex workers stopped with "You've hit your usage limit".
  The announced reset moved from 20:43Z to 2026-12-16T01:44Z.
- Orca reports the limit when a worker hits it. There is no way found to ask in advance.
- Handled: stalled dispatches stopped, tasks moved to Claude workers (D-018).
- Cleared: a Codex worker started at 01:46Z after the reset delivered M-027.
- Again at about 04:40Z on 2026-12-16 (M-026, dispatch `ctx_07733f6ad046`, stopped). Codex
  reported a reset at 06:46Z; start no Codex worker before then.
- Cleared: M-034 was delivered by Codex after that reset.
- Weekly limit hit on 2026-12-16 during M-035 (dispatch `ctx_73184b12be28`, stopped so Orca does
  not resume it). Codex reports a reset at 2026-12-22T00:38Z. Start no Codex worker before then;
  use Claude workers.

## B-007 Codex safety check can stop a worker
- Symptom: "Codex stopped this response after a safety check" (M-002, and M-031 on 2026-12-15,
  a loader robustness review of this project's own code).
- Handled: move the task to a Claude worker in the same worktree.
- Cleared 2026-12-18 02:05Z: the Fuel Gauge plugin (`~/.local/share/fuel-gauge/latest.json`) reads
  Codex at 0% on its 5-hour and weekly windows (weekly resets 2026-12-25T02:06Z), earlier than the
  22nd. Codex workers may be started again (D-018: preferred). Claude read 94% of its week used
  (resets 2026-12-23T01:00Z): start no new Claude worker; Codex takes over coordination when Claude
  runs out. Read the file before launching a worker.
