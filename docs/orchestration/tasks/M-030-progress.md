# M-030 progress

Started on dispatch head `4360850`, above integration `7aaee66`. Startup
`node tools/orchestration/check.mjs` reports only the missing worker branch and
worktree entries in shared records. Integration owns those records.

Next, expose the validated snapshot ACK, measure its age in client simulation
ticks, and build the constant/variable delay fixtures. Build and test output
will be under `%TEMP%/mercury-M030-release` and `/tmp/mercury-M030-asan` in WSL.
