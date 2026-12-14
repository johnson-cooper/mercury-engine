# Current task

T-003 (Codex, worktree `codex-ps2-runtime`, Run `run_c2d29cad9dc7`): PS2 backend for the cooked
scene. See `docs/AGENT_COORDINATION.md`.

When it reports (Claude):
1. Review `git diff ps2game-engine...codex-ps2-runtime`, merge.
2. `cmake --build build --config Debug && ctest --test-dir build -C Debug`.
3. Create a project, `p2e_editor <proj> --build`, compare the PCSX2 picture with
   `p2e_editor <proj> --screenshot ref.png --game`, stop only this worktree's emulator.
4. Update status files and the roadmap.
