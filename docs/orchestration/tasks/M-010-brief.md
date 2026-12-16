# M-010 collision queries and FPS movement regressions

## Takeover by a Claude worker (D-018, 2026-12-15)

The Codex worker stopped at its usage limit during the review follow-up below. Continue in this
worktree; do not restart or discard anything.

- Read `M-010-progress.md` (last section), then `git diff 41eaf71 HEAD`.
- `f372d23` finished the query-side findings. `5580e72` is a WIP commit of its uncommitted
  `fps.c` edit for the capped fall and unchecked step. It was never built or tested: review
  it as untrusted before keeping it.
- Review report and probe: `../mercury-collision-review/docs/orchestration/tasks/M-023-progress.md`
  and `../mercury-collision-review/build/m023/probe.c` (read only).
- Keep the same file ownership. Do not edit the shared records; a `check.mjs` complaint about
  them is expected on this branch.

Dispatch from the verified PAK 6 integration SHA after M-007 is accepted. Read the specs,
AGENTS.md, C4 in docs/INTERFACE_CONTRACTS.md, B-003 and the current query and FPS tests.

Implement the smallest bounded C4 query API that supports shared ray/segment filtering,
sphere or vertical capsule sweeps, and both existing geometry classes. Replace the static
ray rectangle scan with a clipped grid traversal. Preserve the legacy ray and sphere entry
points. Use the new query path to fix steep-slope grounding and thin-wall tunneling in the
FPS controller. Preserve current collision geometry and formats.

Allowed paths: runtime/common/src/collision.c, runtime/common/src/fps.c, a new public
runtime/common/include/p2e/query.h, tests/unit/core/test_collision.cpp and the task report.
M-008 owns world.c, its extracted files and internal.h. Ask before broadening file ownership.

Use repeatable tests for grid corners and boundaries, masks, inside/outside hits, degenerate
segments, starting overlap, wall approach from either side, and walkable versus steep ground.
Keep the existing replay and first-person behavior checks. Compare cell visits and candidate
tests with the old rectangular scan on representative scenes. Report limits, compiler,
runtime observations and any intentionally changed expectations. Use no dynamic runtime
allocation. Build and run focused host regression tests. The coordinator owns the PS2Build
and private PCSX2 validation. Commit the work and M-010-progress.md, report via Orca
worker_done, and preserve the branch and worktree.

## Independent review follow-up

Correct all seven findings in M-023-progress.md, report the disposition of each, and
add focused regressions for the exact reproductions. Keep the new query tie rule and
preserve the legacy ray's observable equal-distance normal reduction. Define a coherent,
tested numeric envelope for the new API or use stable arithmetic for the reported scale
cases. Document that choice in query.h. Stay within the current ownership and avoid changing
PAK validation or legacy input ranges. Ensure both types of downward support, stepless
moving-box grounding and body-checked upward correction work. Re-run the original wall,
ramp, platformer and replay regressions and report ray visit counts. The coordinator will
re-run the PS2Build and emulator acceptance gate.
