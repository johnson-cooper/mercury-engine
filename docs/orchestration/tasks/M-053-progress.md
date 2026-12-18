# M-053 and M-054 worker progress

Base `b66d7c8`, branch `johnson-cooper/mercury-consolenet`. Startup orchestration check reported that the coordinator's records do not yet list this worktree and the racing export worktree. Shared records are coordinator-owned.

## Before the first run

Run the unmodified PS2 arena for 30 minutes with M-052 in place. The launch log is `runtime/ps2/build/m053-baseline-1/console.log`. The harness prints its generated `runtime/ps2/build/network-*` output folder on the first line. Use that run for the M-053 baseline and the first M-054 repro attempt. Next collect the per-stretch prediction maxima, correction counters and receive history, then repeat the unchanged run if there is no unexplained receive gap.

The host cooker and servers are from the integration worktree's Release build. Use its editor Release directory for the desktop executable arguments, which the soak harness checks for existence. The soak runs headless clients.
