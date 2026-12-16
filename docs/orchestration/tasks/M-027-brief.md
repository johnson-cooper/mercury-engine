# M-027 first-person controller update cost

Read AGENTS.md, both Mercury specifications, C4, `tasks/M-010-progress.md` and record R-046.
Start from the integration commit that holds this brief.

M-010 fixed collision defects and made the first-person update dearer. In the scripted
walkthrough in PCSX2 the median update rose from 173 us (before) through 202 us (`fed192d`)
to 285 us (merged). R-046 also holds M-009 and M-011, so confirm the source first.

1. Measure where the time goes: sweeps, ground rays and clearance checks per substep, with a
   host counter harness that is not compiled into shipped code.
2. A likely cause, not measured: `ground()` in `runtime/common/src/fps.c` runs two clearance
   sweeps whenever it corrects upward, which on flat ground happens on most substeps to undo
   that substep's gravity.
3. Reduce the cost without weakening any guarantee. Skipping a check needs an argument why the
   position was already verified; a threshold that lets a gentle ramp creep a head into a
   ceiling is not acceptable. Add a fixture for any case your argument relies on.

Allowed paths: `runtime/common/src/fps.c`, `runtime/common/src/collision.c`,
`tests/unit/core/test_collision.cpp` and `tasks/M-027-progress.md`. Keep every existing
fixture and expectation. No dynamic allocation.

Report host counts before and after, the full CTest result and a PS2Build GCC link. The
coordinator runs the PCSX2 walkthrough and decides acceptance. Call no PCSX2 MCP tool and do
not start an emulator. Commit on the task branch and report with worker_done.
