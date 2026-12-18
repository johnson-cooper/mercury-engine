# M-059 progress

Started from clean b66d7c8 on johnson-cooper/mercury-raceexport. E: had 6.84 GB free. Ran node tools/orchestration/check.mjs. It reported both current dispatch branches and worktrees missing in WORKERS.md, which the coordinator owns.

Implemented racing profile detection for a networked startup track and the template's reachable online track, racing config export, host tool installation and editor launch, and flushing listen/stats output for redirected pipes. Added profile and export CTests and updated the hosting tutorial. Release configuration is in progress. Next are Release build, CTest, installed editor runs and host ASan. Logs will be under build/ and build-asan/.

Configured both isolated MSVC x64 build trees using the integration tree's dependency sources. Release compilation is running with --parallel 2. E: had 6.54 GB free at the last check. Build logs are build/m059-release-build.log and build-asan/m059-configure.log.

The initial Release compilation completed without warnings. Its CMake configure had read the old target list before the source commit, so the first install omitted the racing tools. The incomplete test log and failed install log are saved as build/m059-stale-*.log. Stopped that CTest process and started an explicit configure and incremental rebuild. Both racing CTest entries are present in the ASan configuration.
