# M-058 core.collision fails on Linux and macOS

CI for tag `v0.2.0` (run 50207116114, commit `5c238f8`) failed on three jobs: `desktop
(ubuntu-latest)`, `desktop (macos-15)` and `sanitizers` (Ubuntu), all for one test, `core.collision`
(Windows MSVC passes it, 48/48). The failure line is

    FAIL tests/unit/core/test_collision.cpp:685
      std::fabs(l->position()[0] - x) > 0.5f && l->w.player.grounded && near(l->feet(p), 0)

That is the "Walls turned off the grid axes, under a ceiling that just fits" loop (turn 17, 30 and
61 degrees): the walker pushed into a turned wall under a ceiling that just fits must keep sliding
along it, grounded. On Linux/macOS it does not (stuck, or off the floor), so a float result
differs by platform. The release job (`gh release create` of the archives) is skipped when a test
fails, so there is no 0.2 release until this passes.

Read `AGENTS.md`, `docs/orchestration/HANDOFF.md`, the collision code in `runtime/common`
(`git grep -l 'p2e_.*sweep\|ceiling' runtime/common`), `tests/unit/core/test_collision.cpp`
(the loop, and `room`, `walk`, `feet`, `near`), contract C4 in `docs/INTERFACE_CONTRACTS.md`, and
D-009 or whichever decision covers collision (`git grep -n collision docs/orchestration/DECISIONS.md`).

## Acceptance

1. Find which turn angle fails and why on Linux (a real difference such as floating-point
   contraction `-ffp-contract`, `fabs`/`sqrt` order, an epsilon, uninitialised data or
   undefined behaviour in the collision code, or a test that sits on a knife edge). Reproduce it
   first. `wsl -d Ubuntu` is installed; use it if it already has `gcc`/`g++`, `cmake` and `ninja` or
   `make` (check; **do not install system packages or change WSL or host settings without
   the user**); build in a folder inside this worktree's ignored `build-linux/` on the WSL
   side (copy or use `/mnt/e/...`, the faster the better), not touching `build/`. If it cannot be
   reproduced locally, say so, reason from the CI log (`gh run view 50207116114 --log-failed`, read
   only; never `gh` write commands) and give the most likely cause with the evidence.
2. Fix it in the collision code if it is a real fault (the PS2 target runs the same code, so
   say whether the fix changes behaviour there and run the collision-dependent emulator checks
   that exist: `node tests/emulator/...` for platformer/arena only if `runtime/common` changed),
   or in the test if the case is a knife edge, with the reason stated. Do not loosen a check to
   hide a fault. Add a regression test that fails before and passes after, if the fault is in the
   code.
3. CTest 48/48 on Windows (MSVC Release, no warnings), and on Linux (WSL) if reproducible there;
   ASan on Windows for the collision tests; macOS cannot be run here: say what is unverified.
4. If `runtime/common` changed: `tests/emulator/suite.ps1` is **not** required for this task; run
   `core.*` CTest and the platformer, arena and racing PCSX2 checks (`tests/emulator/platformer.mjs`,
   `arena.mjs`, `racing.mjs` with `build\Release\p2cook.exe`) once, using this worktree's private
   instance only.

## Rules

- Ownership: `runtime/common` collision code, `tests/unit/core/test_collision.cpp`, docs/TESTING.md
  if needed. Do not edit the shared records; do not push, tag or touch GitHub.
- Never use the shared PCSX2, never ports 21512 or 28011, never kill by name.
- Stop and report if free disk on `E:` falls below 4 GB.
- Keep `tasks/M-058-progress.md` in your branch, committed with each step. It ends as your report:
  commit list, exact commands, actual results, what was not verified.
