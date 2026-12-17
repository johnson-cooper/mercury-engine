# M-052 A late frame by phase in the sectors check: progress

Worker: Claude (claude-sonnet-5-5, effort high). Base: 0bbc68c. All PS2 results are from PCSX2
(this worktree's private instance). **Nothing has run on a console.**

## Done

- Cause measured and fixed (`650a398`): the IOP music reader ran above the ROM's file server.
- `sectors.mjs` passes with the music start delayed 0, 50, 100 and 200 ms, three runs each.
- Test settings `P2E_MUSIC_DELAY_MS` and `P2E_STALL_TRACE`; `docs/TESTING.md`.
- MSVC Release without warnings; CTest 43 of 43.

## Next

- Combined suite on `650a398`, output `runtime/ps2/build/suite-m052`; then the final report here.

## Uncommitted

Nothing.

## How to check

```powershell
node tools/emulator/pcsx2-instance.mjs setup
$env:P2E_MUSIC_DELAY_MS = 100
node tests/emulator/sectors.mjs build/Release/p2cook.exe build/editor/Release/mercury-engine.exe
```
