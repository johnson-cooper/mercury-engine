# M-053 and M-054 worker progress

Base `b66d7c8`, branch `johnson-cooper/mercury-consolenet`. Startup orchestration check reported that the coordinator's records do not yet list this worktree and the racing export worktree. Shared records are coordinator-owned.

## Before the first run

Run the unmodified PS2 arena for 30 minutes with M-052 in place. The launch log is `runtime/ps2/build/m053-baseline-1/console.log`. The harness prints its generated `runtime/ps2/build/network-*` output folder on the first line. Use that run for the M-053 baseline and the first M-054 repro attempt. Next collect the per-stretch prediction maxima, correction counters and receive history, then repeat the unchanged run if there is no unexplained receive gap.

The host cooker and servers are from the integration worktree's Release build. Use its editor Release directory for the desktop executable arguments, which the soak harness checks for existence. The soak runs headless clients.

## First launch and diagnostic retry

The first attempt staged `runtime/ps2/build/network-9jDUE2`. PS2Build built both ELFs. The private instance connected at frame 656 and received its first snapshot at frame 657, but the runner observed the joined console already playing and kept waiting for the earlier transient state. Retry with a test-only fix to accept either joined state and with periodic prediction and correction samples. The retry uses engine code from the same base. Its launch log is `runtime/ps2/build/m053-baseline-2/console.log`.

The prediction samples cover connected frame windows, with the peak frame number, time and replay steps on that frame. Correction figures are cumulative for each session attempt and reset at a new session. The server-gone records carry the EE's datagram totals and the relay's last-three-seconds count. That relay count is not an adapter ingress measurement.

Next run the corrected harness and measure before changing prediction.
