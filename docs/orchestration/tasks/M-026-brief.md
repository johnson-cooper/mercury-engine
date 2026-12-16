# M-026 interactive desktop client for the two-player slice

Read AGENTS.md, `docs/NETWORK_PROTOCOL.md`, `tasks/M-012-brief.md`, `p2e/netgame.h`,
`tools/netplay/` and `editor/viewport/renderer.*`. Start from the integration commit named at
dispatch.

The slice has a server and two headless, scripted clients. Make a client that people can play.

## Task

- A windowed client, built only when the editor is built (SDL3 and OpenGL are there already; add
  no dependency). It connects like `tools/netplay/client.c`, sends the held pad state at 60 Hz
  through `p2e_netgame_client_send`, applies snapshots and draws the world with the shared runtime
  draw path and the editor's renderer. Reuse that renderer; do not copy it or give it network
  code.
- Input: keyboard (arrows or WASD, Space as cross, as the editor's Play mode maps them) and SDL
  gamepads. Two people on one computer must be able to play: one window on the keyboard and one on
  a pad that keeps working while its window has no focus, or two pads. Say how a pad is chosen.
- Show on screen or in the title: connecting, waiting for a player, playing, server gone, rejected
  and scene changed. Closing the window ends cleanly.
- Something to play: documented steps, or a small command, that produce a two-actor PAK and start
  the server and both clients on 127.0.0.1. No checked-in binaries or copyrighted assets.
- A non-interactive check: scripted input, a frame limit and a screenshot, so it can be verified
  without a person. Add a CTest if it can run without a display; otherwise say how to run it.
- Positions may jump at the 15 Hz snapshot rate. Simple interpolation is allowed if small; no
  prediction.

## Acceptance

- Two windowed clients and the server on one machine: scripted input moves both actors and both
  screenshots show the server's final positions.
- MSVC Release without warnings, full CTest, the net tests under ASan. Offline PS2 and editor
  targets still link no network code (show the guard). The headless programs behave as before.
- `docs/MULTIPLAYER.md`: how to run it, what works, what has only been tried on one computer, and
  that no person has to be assumed to have played it unless one did.

## Ownership

`tools/netplay/**`, netplay lines of `CMakeLists.txt` and `editor/CMakeLists.txt`,
`tests/unit/net/**`, `docs/MULTIPLAYER.md`, and `tasks/M-026-progress.md`. Ask before editing
`editor/viewport/**` beyond what reuse needs, `runtime/**` or the protocol. No PCSX2 is needed.
