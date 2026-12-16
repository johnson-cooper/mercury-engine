# M-027 first-person controller update cost

Worker branch `johnson-cooper/mercury-fps-cost`, clean base `609de8e`. The brief
was introduced at `0930185`, an ancestor. Both controller and collision sources
match R-046's `49e2569`. Startup check flags this worktree and branch missing
from WORKERS.md; shared records belong to integration.

## Baseline host measurement

`build/m027/count.ps1 base` builds a temporary GCC host harness around the
existing `tests/emulator/walkthrough.c` pad driver and a host-cooked Relay
Station PAK. Instrumentation lives only in a generated copy of fps.c. It counts
each slide/ground attempt and each query by call site, including retries, then
sums each result's visited cells and candidates. The base finished in 1,711
ticks, 3 cells collected, no respawn and one restart, as in R-046. It spent
3,422 movement sweeps, 1,667 ground rays and 3,260 clearance sweeps in 1,711
substeps. Clearance accounts for 48.8% of the sphere queries and 99,424 of
205,410 sphere candidate references. Host counts do not attribute EE time or
rule out costs from the other merged milestones.

Next optimize the query internals while preserving all clearance sweeps and
then compare the same host walkthrough and run CTest and PS2Build. No
uncommitted source changes. Host artifacts are under build/m027 and
build/Testing.
