# Current task

Milestone 4 (2D engine), on branch `ps2game-engine`. Two workers are open:

| Task | Worker | Worktree | Waiting for |
|---|---|---|---|
| T-004 PS2 2D renderer: tests, scene changes, measurements, USB note | Claude (took over from Codex) | `codex-ps2-runtime` | report |
| T-005 PS2 SPU2 audio | Claude (took over from Codex) | `codex-ps2-audio` | report |

When they report: review the diff, merge, rebuild, run `ctest`, then in PCSX2 check the
platformer with sound, a level transition and pad input. Then close Milestone 4.

Waiting on the user: engine license choice (`docs/LICENSING.md`), physical PS2 test.
