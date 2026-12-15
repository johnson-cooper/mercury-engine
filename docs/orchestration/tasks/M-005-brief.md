# M-005 brief (as given to the worker, 2026-12-14)

M-005: PS2 builds leave disabled engine features out.

You are in the existing worktree codex-ps2-runtime. Check that it is clean, then create branch
mercury/ps2-features from mercury/integration (commit 703ad27 or later) and work there, only there.
Read first: MERCURY_ENGINE_MASTER_PROMPT.md (sections 2, 3), AGENTS.md, docs/INTERFACE_CONTRACTS.md
("Feature manifest", "Source layout"), docs/research/mercury-audit-ps2.md (memory today and profile
opportunities). The project-side feature list is already implemented (tools/asset_cooker/project.hpp).
State your plan, invariants and expected savings before editing.

Contract: the PS2 build receives P2E_FEATURE_2D, P2E_FEATURE_3D, P2E_FEATURE_AUDIO,
P2E_FEATURE_MUSIC_STREAM and P2E_FEATURE_SAVE as 0 or 1, each defaulting to 1, plus the existing
P2E_MMCE. MUSIC_STREAM needs AUDIO. A disabled feature links no IRX and reserves no pool of its own.
A script call into a disabled feature fails like a missing device. With everything enabled the build
behaves as it does now.

Paths you may change: runtime/ps2/**, tests/emulator/**, tools/hardware/**, docs/BUILD_SYSTEM.md,
docs/MEMORY_BUDGETS.md, docs/TESTING.md. runtime/common, editor and tools/asset_cooker belong to the
coordinator: if a gate is needed in runtime/common, ask with `orchestration ask`.

Do, committing each step:
1. Gate 3D (VU/VIF chains, cached mesh lists, microprogram, mesh path), then audio (IRX, sample and
   stream buffers), streamed music (stream workers and ring), saving (never breaking card boot, which
   needs its modules), and confirm P2E_MMCE. If gating 2D reclaims nothing worth its complexity, say
   so with numbers and leave it.
2. Say exactly, in docs/BUILD_SYSTEM.md, what the coordinator's build step must change in the staged
   ps2.yaml for each combination: defines, embed_irx entries, sources, libraries, IOP targets. A test
   helper in tests/emulator that generates that yaml from a feature set is the reference.
3. Tests: a full build stays as it is; a 2D-only game and a 3D-only game build warning-free, link only
   the modules they need (check the generated IRX list and symbols) and run in PCSX2.
4. Measure per configuration: ELF size, EE BSS and PT_LOAD, embedded IRX bytes, IOP free memory.

Environment: Windows. PS2Build only (`ps2build`, --toolchain gcc); no SDK install or update. The
machine is short of memory and C: space: one build or emulator run at a time, TEMP and TMP set to
<worktree>/build/tmp, no WSL, no desktop CMake build. Use read-only the host tools already built:
E:/orca/workspaces/ps2game-engine/ps2game-engine/build/Release/p2cook.exe and
.../build/editor/Release/mercury-engine.exe. Emulator: only this worktree's private instance
(`node tools/emulator/pcsx2-instance.mjs setup|launch|stop|status`); never launch the shared install,
never connect to ports 21512 or 28011, never kill by process name, and call no pcsx2 MCP tool. The
combined suite is tests/emulator/suite.ps1. Make file edits with your normal editing tool, not through
scripts evaluated from environment variables. Do not push, merge, release or touch main or the
integration branch.

Done when the above is committed, the suite passes, and you report with worker_done: commit hashes,
commands and actual results, the size table, what you could not gate and why. Emulator results are not
hardware results.
