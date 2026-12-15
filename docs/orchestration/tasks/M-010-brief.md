# M-010 collision queries and FPS movement regressions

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
