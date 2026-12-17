# Netplay

There are three hosted games: the two-actor 2D game below, for two players; the
[first-person arena](#first-person-arena), for two to four; and the
[co-op role-playing game](#co-op-role-playing-game), for two. Each is one dedicated server and its
clients. The clients are desktop programs; the arena and the role-playing game also have a
[PlayStation 2 client](#playstation-2-client).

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
runs the rules. `netplay_arena_desktop` draws the match with the editor's renderer. Two, three or
four people take the first sides and drones the rest; the first to five wins. Each person sees the
others as boxes with visors. The score line names your seat and lists the four sides' scores.

Cook the arena with `p2cook` and start the server, then one client per player, each in its own
terminal. These are the paths of a Windows Release build.

```powershell
build/Release/p2cook.exe new build/arena/project "Foundry Circuit" arena
build/Release/p2cook.exe cook build/arena/project/project.p2proj build/arena/GAME.PAK
build/Release/netplay_arena_server.exe --pak build/arena/GAME.PAK --port 47800
build/editor/Release/netplay_arena_desktop.exe --pak build/arena/GAME.PAK --port 47800
build/editor/Release/netplay_arena_desktop.exe --pak build/arena/GAME.PAK --port 47800
```

The programs default to 127.0.0.1; use `--address` for another. For three or four, give the server
`--players 3` or `--players 4` and start that many clients. The server waits 30 seconds for the
players. The title shows the connection state and which player you are.

| Action | Keyboard | Pad (`--pad N`) |
|---|---|---|
| Move | W A S D | D-pad or left stick |
| Look | Arrow keys | Right stick |
| Jump | Space | South |
| Fire | J or left Ctrl | R1 |
| Swap weapon | Q or Tab | L1 |
| Restart after a result | Enter | Start |

The keyboard is read only while the client's window has focus. There is no mouse look.

**Server options.** `--players` is 1 to 4, 2 if not given; 1 starts with one person against three
drones. `--ticks N` stops
after N ticks, and `--result path` writes the final state and counters. `--after-result N` stops
N ticks after somebody has won, instead of waiting for Start. `--join seconds` is how long to
wait for the players (30; 0 is for ever). `--loss percent` with `--seed` drops datagrams for
testing.

**Scripted clients.** `--pattern hunt` plays by itself, `walk` and `idle` are simpler, and
`--script file` replays input as the 2D client does. `--ticks N` exits after the server's tick N,
and `--screenshot file.bmp` saves that last picture.

**Content.** All clients need the server's PAK. The players after the first are the template's
"Second player", "Third player" and "Fourth player" entities; a project that rebuilds them passes
`--actor <hex id>` for each, in that order, to the server and every client. A project made before
four players has only the second: it plays two.

**Feel.** Your own movement and look answer at once: the client [predicts](NETWORK_PROTOCOL.md#prediction-interpolation-and-lag-compensation)
them and corrects itself from the server's snapshots. The other players and what moves are drawn
between snapshots, 133 ms behind the newest. The server judges a rifle shot against what the
shooter was looking at, up to 500 ms back, and never through a wall. Everything else is the
server's and takes a round trip: firing, hits, damage, pickups and score.

**Limits.**

- The desktop client has no audio. Its views ask for their shot sounds, and jump and movement
  sounds are not replicated at all.
- Only the rifle is lag compensated. A pulse bolt leaves from where the server has you and meets
  others where the server has them: lead a moving target.
- Above about 300 ms of round trip a shot is judged less far back than what you saw.
- A shot can hit you a moment after you have reached cover, as the shooter saw you before it.
- Players pass through each other.
- A client does not run keyframe animations or spins; it shows what snapshots carry.
- Up to 48 changed entities fit a snapshot. The arena used 11 at most in the runs made.
- A change to another scene stops the client. A restart of the match does not.

The CTest `netarena` runs the server with two, three and four scripted clients over an impaired
in-process link to the score limit and compares their final scores and entities with the server's.
It also measures prediction, interpolation and shots that were on target in the shooter's view.
Human play, pads, and two computers have not been tried.

**Bandwidth** (UDP payload, from that test): each client takes 6.8 KB/s with two players, 8.2 with
three and 8.6 with four, and sends about 4.5 to 4.9 KB/s.

## Co-op role-playing game

Two people play The Quiet Bell, the [role-playing template](GAMEPLAY.md), from the title to the
ending. `netplay_rpg_server` runs every rule: movement, foes, both combat rule sets, loot, items,
the quest, dialogue and the doors. `netplay_rpg_desktop` and the console send their controls and
show what they are told ([protocol](NETWORK_PROTOCOL.md#party-snapshot)).

```powershell
build/Release/p2cook.exe new build/coop/project "The Quiet Bell" rpg
build/Release/p2cook.exe cook build/coop/project/project.p2proj build/coop/GAME.PAK
build/Release/netplay_rpg_server.exe --pak build/coop/GAME.PAK --port 47800
build/editor/Release/netplay_rpg_desktop.exe --pak build/coop/GAME.PAK --port 47800
build/editor/Release/netplay_rpg_desktop.exe --pak build/coop/GAME.PAK --port 47800
```

The game starts once both have joined. The keyboard is W A S D (or the arrows) to walk and pick,
Space to act, Q or Tab for the bag and K to back out; `--pad N` uses a gamepad. The desktop client
has no audio.

### Rules

- **One screen's worth, two people.** Each camera follows its own character; `YOU: P1` or `P2`
  names you. Both see the same bag, quest, level and messages ("you" in a message means the party).
- **Health** is each player's own. A tonic heals whoever holds the bag.
- **Talking and the bag.** Whoever opens a conversation or the bag leads it, and only their controls
  work it. The level waits, as it does for one player. The other sees the same box with
  `PLAYER 1 IS SPEAKING` or `PLAYER 1 HAS THE BAG`. The first player picks on the title screen.
- **Items and the quest** are shared: what either takes from a chest or a person is the party's.
- **Real time:** foes go for the nearer player on their feet. Either strikes and either is struck.
- **Turn by turn:** whoever touches the foe acts first. After each of its strikes the turn passes to
  the other player, if on their feet. The screen says whose turn it is.
- **One down.** At 0 health a player lies where they fell until the other stands beside them and
  presses the action button (they get up with 10), or until the party changes place (full health).
  When nobody present is standing, the party falls as one player would: back to the village, both
  whole.
- **Doors** take both, whoever walks through.

### Leaving and coming back

The server frees a seat after 5 seconds of silence. That player's character leaves the level; the
other plays on, leading whatever the absent one led, and sees `P1 IS AWAY` or `P2 IS AWAY`. With
nobody seated the game stops where it is. Whoever joins takes the free seat, the same client or
another, stands beside the other player and gets the whole state at once. A client whose own link
broke shows that the server stopped answering; Start (console) connects again, and may be told the
server is full for a moment until the old seat is freed.

A match waits for both players to join before it starts. The server does not end a match by
itself: stop it to start another. `--join seconds` bounds the wait for the first two (30; 0 is for
ever), `--ticks`, `--after-result`, `--result`, `--loss` and `--seed` are as for the arena.

### Saving

A game on a server is not saved. The title does not offer Continue, and the bag offers neither
Save game nor Quit to title. Stopping the server ends the game.

### Limits

- Two players. No offline play in a build with the network.
- Nothing is predicted: your own walking answers after a round trip. What moves is drawn over four
  ticks between snapshots.
- A project's own script works over a network only if it is written for two, as the sample's is
  ([the script](GAMEPLAY.md#two-players-over-a-network)), and every level with a player needs a
  second one with the ID `52b0000000000002`. Scenes may have at most 512 entities, 48 of which away
  from where they were authored show their place.
- Players pass through each other.
- Human play, pads, two computers and a real console have not been tried.

CTest `netparty` plays the game to its end with two scripted players over an impaired in-process
link, under both rule sets, with players leaving and rejoining. Each client there took 3.1 to
3.7 KB/s of UDP payload and sent 3.6 to 4.6 KB/s. A scripted client, `--pattern bot` (with
`--rules real` or `turns` if it sits first), plays the game by itself.

## Long games and bad networks

What happens to a player when the network or the server fails, for both games:

| What happens | What the client does |
|---|---|
| Delay, jitter, loss, duplicated and reordered datagrams | Plays on. Held controls and the next snapshot make up what was lost |
| Silence shorter than 3 s | Plays on |
| Silence of 3 s or more | The console says the server stopped answering. If the network returns while the server still holds the seat, it carries on by itself |
| Silence longer than the server waits (arena 15 s, party 5 s) | The server has freed the seat. The same client, or another, takes it by connecting again: Start on the console |
| Connecting again while the server still holds the old seat | "The server is full" for up to that time; Start again |
| The server is stopped and started | Every client says so, and joins the new server by the same action |

A desktop client does not connect again by itself: the arena's says `Server gone` after 15 s and
the party's exits. Restart it.

The server has **no authentication**, as for a controlled local network:

- A stranger who completes the handshake with the same game data holds a seat like any player.
- Anyone who can send datagrams with a player's address, port and session can stop that player
  being heard until the server frees the seat and the player joins again.
- HELLOs alone cannot keep players out: a seat only reserved by one is given to whoever
  completes the handshake ([protocol](NETWORK_PROTOCOL.md#seats-and-half-open-handshakes)).
- A flood large enough to fill the socket's buffers loses honest players' datagrams too.

Two things seen in the long PCSX2 runs:

- The arena client replays up to 64 commands in one frame after a late snapshot. The worst such
  frame took 16.1 of the 16.7 ms; none was late.
- In one of two 30-minute arena runs the console twice received nothing for 5 to 11 s on a clean
  network, said the server had stopped answering and connected again. The datagrams it had been
  sent arrived afterwards in one burst. The cause, below the engine's sockets, was not found.

The runs that show this, and how to repeat them, are in
[testing](TESTING.md#long-and-hostile-network-runs). They use scripted players on one computer and
PCSX2; no people, no second computer and no console.

## PlayStation 2 client

A build of the arena or of the role-playing game with the **Network** feature joins that game's
dedicated server as one of its players, over the console's Ethernet adapter. Which of the two it
is comes from the game's first scene: first-person players make it the arena, otherwise the party
game. The server stays authoritative and the protocol is the one the desktop client speaks. The
console can play with desktop clients and other consoles. It has been run in PCSX2 only; **no real console has been tried**.

A game built with the feature is a client and nothing else: it has no offline play.

### 1. Start the server

Cook the game, then start its server on the address of the computer's network card, not
127.0.0.1. Both sides need the same game data, so cook the project the console build comes from.
This is the arena; for the role-playing game use `netplay_rpg_server` and `netplay_rpg_desktop`.

```powershell
build/Release/netplay_arena_server.exe --pak build/arena/GAME.PAK --address 192.168.1.10 --port 47800 --join 0
build/editor/Release/netplay_arena_desktop.exe --pak build/arena/GAME.PAK --address 192.168.1.10 --port 47800
```

If the system's firewall asks, allow the server on your private network.

### 2. Build the console game

Turn **Network** on in the project's features (the editor's list, or `"network"` in
`project.p2proj`). It is off in every template and new project, and costs memory
([figures](MEMORY_BUDGETS.md#network-client-m-048)). Build or export as usual. The cooked
`GAME.PAK` is the same with the feature and without it.

### 3. Set NETWORK.CFG

The game reads `NETWORK.CFG` from the folder of `GAME.PAK` when it starts. An export writes one
with no server set, and never replaces one you have edited with that template. A
`network.cfg` in the project folder is exported instead, every time. A disc cannot be edited:
put the file in the project before making the image.

```text
server=192.168.1.10
port=47800
ip=dhcp
```

| Key | Value |
|---|---|
| `server` | The server's IPv4 address. Required. Names are not looked up |
| `port` | 1 to 65535; 47800 if not given |
| `ip` | `dhcp` (the default), or the console's fixed address |
| `netmask` | Required with a fixed address |
| `gateway` | For a fixed address, to reach a server on another network |
| `actor`, `actor3`, `actor4` | Hex entity IDs of the second, third and fourth players, if the project changed the template's. The party game uses only `actor` |

`#` starts a comment. The file is at most 1024 bytes. An unknown or repeated key or a bad value
is said on screen with its line.

An exported game is `GAME.ELF`, `GAME.PAK`, `NETWORK.CFG`, `README.TXT` and `LICENSES.TXT`, the
last with lwIP's notice. `p2cook export --elf` cannot tell whether the ELF it is given was built
with the network: build it from the same project, or use the editor's export.

### PCSX2

In **Settings > Network & HDD** enable Ethernet, set the device type to **Sockets**, choose the
computer's network adapter and turn **Intercept DHCP** on for `ip=dhcp`. Give `server=` the
computer's LAN address: the Sockets device does not reach 127.0.0.1.

### What the screen says

| Message | Meaning |
|---|---|
| Starting the network adapter | Loading the drivers and waiting for the link |
| No network adapter | No adapter, or its driver did not start. Restart with one fitted |
| NETWORK.CFG cannot be used | Missing or wrong; the second line says why. Start reads it again |
| No network link | The cable or the other end |
| Getting an address / No address from DHCP | Start asks again |
| Connecting / No answer from the server | Nothing answered for 5 seconds |
| The server refused this game | It runs other game data |
| The server is full | Every place is taken |
| Connected, waiting for the other players | The match starts when all are there |
| The server stopped answering | Nothing for 3 seconds. Start connects again |
| The server changed scene | The arena client stays in one scene. The party client follows |

Start or Cross retries where the screen says so. While playing, Start restarts a finished match,
as on the desktop. A link that drops for a moment and returns needs nothing.

### Behaviour and limits

- Held input goes out at 60 Hz. The arena's prediction, interpolation and lag compensation are as
  for the desktop client, above; the party game has none. The frame never waits:
  the socket is nonblocking, at most 64 datagrams are taken a frame, and anything malformed or
  unexpected is dropped by the protocol's rules.
- Sounds the views ask for are played. Jump and movement sounds are not replicated.
- A scene with first-person players is the arena's; any other needs a second 2D player in every
  level, as the role-playing template has, or the game stops at start with a message.
- Starting a game from a launcher that keeps its own network stack running (ps2link) is not
  supported.

`node tests/emulator/network.mjs` runs both games in PCSX2 against their servers
([testing](TESTING.md#network-client-on-pcsx2)). CTest `netconfig` covers the settings file and
`netplay_client_states` the client's states and two clients against the server over an impaired
in-process link.
