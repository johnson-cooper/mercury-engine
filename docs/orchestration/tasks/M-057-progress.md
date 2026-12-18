# M-057 progress

Base a091264. Worktree started clean with 11.8 GB free on E:. The orchestration check ran in the worker worktree. M-056 is outside this base. C24 fixes co-op at two seats; arena supports two through four.

The isolated MSVC Release baseline is building in build/ using dependency sources from the integration build. Commands and results will be recorded below. Next is shared export and host-only co-op config support, then the editor process owner and tests. There are no uncommitted source edits.

Implemented dedicated-server export, co-op config loading, and the editor's network playtest panel and process owner. Added export and process CTests plus scripted editor playtest support. The current build's logs are m057-configure.log and m057-baseline.log in this worktree and build/m057-asan-*.log. The first Release build regenerated after source edits, so it will not be reported as a pristine baseline. Next: build the current revision, run CTest and the scripted editor, and capture the panel for the website. No PS2 files, staging files, shared records or contracts were edited.

Follow-up before verification: normalize an existing destination selected with a trailing separator, reject invalid scripted client counts, and match the cooker executable via its path or PATH entry. The worker's initial orchestration check exited 1 because WORKERS.md lacks the newly dispatched branch and worktree. Shared records belong to the coordinator.

Source inspection caught a profile detection error before the first test run. Secondary bodies inherit the primary player's movement settings and lack their own Player or FpsPlayer component. The selector now uses the reserved guest IDs and checks the authored primary and body shape.

Targeted MSVC AddressSanitizer playtest_process passed (1/1) with the ASan runtime on PATH. The site built 21 pages using the local build/site-python dependency folder. dumpbin /dependents on the Release server confirmed its VCRUNTIME140.dll dependency. The generated hosting README now names the Visual C++ Redistributable prerequisite for MSVC packages. Full tests and the editor capture are next.

The first desktop build reported C4458 for the local host-tool path hiding Editor::tools. Renamed the local and added the playtest startup error to the editor log for scripted diagnostics. The final build will recompile this translation unit.
