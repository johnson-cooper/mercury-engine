# M-007 PAK 6 implementation

Use an isolated Codex worktree from the integration commit that introduces this brief. Verify
HEAD, branch and clean status. Read the Mercury specs, AGENTS.md and C1 in
docs/INTERFACE_CONTRACTS.md. Implement the approved contract without changing project JSON,
save schema, plugin ABI or unrelated runtime behavior. Ask the coordinator about any contract gap.

Authorized paths: runtime/common/include/p2e/{format,runtime}.h, runtime/common/src/pak.c,
runtime/ps2/ee/{loader.c,p2e_features.h}, tools/asset_cooker/{cook.cpp,project.hpp},
tests/unit/core/**, tests/unit/test_headless.cpp, tests/fixtures/**, and any PAK layout checks
in tests/emulator/** that need revision. Contact the coordinator before editing other paths.
M-006 separately owns CMakeLists.txt, runtime/net/** and tests/unit/net/**.

Implement PAK 6 with explicit layout assertions. Keep existing field offsets and additive
public runtime APIs. Check old PAK version before requiring the new header size. Retain the PAK 5
binary and original source fixture, and add a independently inspected PAK 6 golden file as
tests/fixtures/README.md requires. Tests must cover exact old-version rejection, deterministic
hash including streamed data, profile requirements, stable entity lookup and invalid/duplicate
indices or IDs. Use existing test conventions. Keep dense traversal, saved scene IDs and
streaming behavior unchanged. Measure fixture PAK/resident bytes before and after.

Use only MSVC host CMake and PS2Build for console builds. Place TEMP/TMP inside your worktree.
Avoid WSL. The coordinator is running a combined suite in its worktree. Develop and run focused
unit checks if practical, but message the coordinator before a full build so resource use can
be serialized. Do not use a PCSX2 MCP tool or launch an emulator. The coordinator will run the
combined suite against the candidate before accepting it. Record any test gaps explicitly.

Commit source and docs/orchestration/tasks/M-007-progress.md in the worker worktree. Report
the commits, commands, results, byte deltas and residual issues through Orca worker_done.
Keep the branch and worktree. Do not merge, push, release or change other worktrees.
