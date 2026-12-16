# Desktop two-player netplay

There are two hosted games: the two-actor 2D game below, and the
[first-person arena](#first-person-arena). Both are one dedicated server and two desktop clients.
No PS2 client exists yet.

`netplay_desktop` is a standalone SDL3 and OpenGL client built with
`P2E_BUILD_EDITOR=ON`. Build the normal desktop configuration to get the
client, server, and fixture generator. The fixture generator cooks the
platformer template with a second robot and generates all art and audio
locally.

## Play on one computer

Connect a gamepad before starting. Run the following from the repository
root, substituting your build directory if needed. This Windows Release
example uses a Visual Studio multi-configuration build.

```powershell
node tools/netplay/desktop-demo.mjs build/Release/netplay_server.exe build/editor/Release/netplay_desktop.exe build/Release/p2e_netgame_tests.exe build/netplay-demo
```

The script prints its run directory, cooks the PAK there, starts the server
on a free UDP port on 127.0.0.1, and opens two clients. Move the windows
side by side. Focus the keyboard window and use arrows or WASD and Space
(jump). The pad window accepts the D-pad or left stick and the south button
(jump) while the keyboard window has focus. Closing both client windows
stops the demo server.

`--pad N` selects the Nth gamepad recognized by SDL at startup (one-based)
and prints the selected name to the terminal. Connect devices in the same
order before launching either process. Omit the flag for keyboard only, or
pass a final numeric argument to the demo script to change its pad index
from 1. A disconnected pad sends neutral input. Restart the client to
select a device again.

For two pads, launch the programs separately in three terminals. Run the
fixture generator as `p2e_netgame_tests --pak GAME.PAK` first. On Linux with
a single-configuration build, the executables are typically
`build/netplay_server`, `build/editor/netplay_desktop` and
`build/p2e_netgame_tests`. Use the following arguments with the actual
paths on your system.

```text
netplay_server  --pak GAME.PAK --actor 12345678abcdef01 --actor 12345678abcdef02 --port 47800
netplay_desktop --pak GAME.PAK --actor 12345678abcdef01 --actor 12345678abcdef02 --port 47800 --pad 1
netplay_desktop --pak GAME.PAK --actor 12345678abcdef01 --actor 12345678abcdef02 --port 47800 --pad 2
```

All programs default to 127.0.0.1. Both clients need the same PAK and
authored second-actor IDs as the server. The server assigns player slots in
join order. The title shows Connecting, Waiting for a player, Playing,
Server gone, Rejected, or Scene changed. A terminal session state stays
visible until the window closes. Restart the client to reconnect.

The server runs the two-actor simulation at 60 Hz. Clients send held input
at 60 Hz and show the latest authoritative actor positions at 15 Hz. The
client draws the startup scene through the runtime and editor renderer.
Scene transitions, audio playback, and replication of other dynamic scene
state are outside this slice.

## Scripted check

On a machine with a working OpenGL 3.3 display, run the demo command with
`--check` immediately after the script name.

```powershell
node tools/netplay/desktop-demo.mjs --check build/Release/netplay_server.exe build/editor/Release/netplay_desktop.exe build/Release/p2e_netgame_tests.exe build/netplay-demo
```

Both clients hold Right for 25 input ticks. They exit after drawing the
server's final tick 180, with a 900-render-frame limit. The run directory
contains the PAK, server and client state files, and two BMP captures.
The check requires both actors to move, both client states to equal the
server's final state, and both robot colors to appear at the server's
positions in each capture. It uses no keyboard or gamepad.

On Linux with Node, Xvfb, xauth, and an X11-capable OpenGL driver (Mesa
software rendering works), CMake registers the same check as
`ctest --test-dir build -R '^netplay_desktop$' --output-on-failure`. It
opens the windows on Xvfb and needs no physical display. On other systems
use the visible-window command above.

The scripted verification covers loopback on a single computer. Human
play, physical gamepads, cross-machine sessions and console play remain
unverified for this client.

## First-person arena

`netplay_arena_server` is the dedicated server built with the arena template's script. It alone
runs the rules. `netplay_arena_desktop` draws the match with the editor's renderer. Two people take
the first two sides and drones the other two; the first to five wins. Each person sees the other as
a box with a visor.

Cook the arena with `p2cook` and start the server, then one client per player, each in its own
terminal. These are the paths of a Windows Release build.

```powershell
build/Release/p2cook.exe new build/arena/project "Foundry Circuit" arena
build/Release/p2cook.exe cook build/arena/project/project.p2proj build/arena/GAME.PAK
build/Release/netplay_arena_server.exe --pak build/arena/GAME.PAK --port 47800
build/editor/Release/netplay_arena_desktop.exe --pak build/arena/GAME.PAK --port 47800
build/editor/Release/netplay_arena_desktop.exe --pak build/arena/GAME.PAK --port 47800
```

The programs default to 127.0.0.1; use `--address` for another. The server waits 30 seconds for
both players. The title shows the connection state and which player you are.

| Action | Keyboard | Pad (`--pad N`) |
|---|---|---|
| Move | W A S D | D-pad or left stick |
| Look | Arrow keys | Right stick |
| Jump | Space | South |
| Fire | J or left Ctrl | R1 |
| Swap weapon | Q or Tab | L1 |
| Restart after a result | Enter | Start |

The keyboard is read only while the client's window has focus. There is no mouse look.

**Server options.** `--players 1` starts with one person against three drones. `--ticks N` stops
after N ticks, and `--result path` writes the final state and counters. `--loss percent` with
`--seed` drops datagrams for testing.

**Scripted clients.** `--pattern hunt` plays by itself, `walk` and `idle` are simpler, and
`--script file` replays input as the 2D client does. `--ticks N` exits after the server's tick N,
and `--screenshot file.bmp` saves that last picture.

**Content.** Both clients need the server's PAK. The second player is the template's "Second
player" entity; a project that renames or rebuilds it passes `--actor <hex id>` to all three.

**Limits.**

- The client has no audio. Its views ask for their shot sounds, and jump and movement sounds are
  not replicated at all.
- No prediction and no lag compensation: the camera follows the server, so it lags by the round
  trip, and a shot is judged against the server's world.
- Players pass through each other.
- A client does not run keyframe animations or spins; it shows what snapshots carry.
- Up to 48 changed entities fit a snapshot. The arena used 11 at most in the runs made.
- A change to another scene stops the client. A restart of the match does not.

The CTest `netarena` runs the server and two scripted clients over an impaired in-process link to
the score limit and compares their final scores and entities with the server's. Human play, pads,
and two computers have not been tried.
