# M-030 progress

Started on dispatch head `4360850`, above integration `7aaee66`. Startup
`node tools/orchestration/check.mjs` reports only the missing worker branch and
worktree entries in shared records. Integration owns those records.

Next, expose the validated snapshot ACK, measure its age in client simulation
ticks, and build the constant/variable delay fixtures. Build and test output
will be under `%TEMP%/mercury-M030-release` and `/tmp/mercury-M030-asan` in WSL.

Implemented the bounded tick estimator, kept the packet and server behavior
intact, and wired the netplay client through it. The in-process fixture passes
every constant delay from 0 through 800 ms RTT and both delay steps. The
low-delay impaired fixture matches the fixed-lead counters.

Strict GCC C99 passes. The first full MSVC Release CTest passed 28/28. MSBuild
warned about intermediate files under the OS temp directory (MSB8029), so the
final clean Release build will use `E:/orca/mercury-M030-release`. The WSL
ASan run is at `/tmp/mercury-M030-asan`. Next, finish both and record evidence.
