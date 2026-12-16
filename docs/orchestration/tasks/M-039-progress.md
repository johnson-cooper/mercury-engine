# M-039 progress

Base: `86fa4db` on `johnson-cooper/mercury-arena-net`. Worker: Claude, claude-sonnet-5-5.

## Done

- Runtime: first-person second actor, actor and view calls, rules/view behaviours, camera choice.
- WORLD_SNAPSHOT (kind 8) codec and session send/receive; netgame queue and clock shared.
- Existing core, arena, net, session, netgame and netplay CTest passed (MSVC Release).

## Next

- Arena rules/view split and template entities.
- Arena server and client modules, programs, tests.
- Windowed client, screenshots, ASan, PS2Build, PCSX2 arena check, documents.
