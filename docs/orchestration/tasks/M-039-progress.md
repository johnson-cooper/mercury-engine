# M-039 progress

Base: `86fa4db` on `johnson-cooper/mercury-arena-net`. Worker: Claude, claude-sonnet-5-5.

## Done

- `cff65e9` runtime: first-person second actor, actor and view calls, rules/view behaviours, camera
  choice; WORLD_SNAPSHOT (kind 8) codec and session send/receive; netgame queue and clock shared.
- `34b8c7a` arena script split into rules and views; second player in the template.
- Arena server and client modules (`runtime/net/src/netarena.c`), `netplay_arena_server`,
  `netplay_arena_desktop`, codec, runtime and impaired loopback tests (CTest `netarena`).
  MSVC Release built without warnings; full CTest 30 of 30 passed.

## Next

- Real match with the two windowed clients and screenshots.
- ASan, PS2Build link and PCSX2 arena check, documents, final report.
