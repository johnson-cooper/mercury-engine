# Netplay

There are four hosted games: the two-actor 2D game below, for two players; the
[first-person arena](#first-person-arena), for two to four; the
[networked race](#networked-race), for one to four people and up to three computer cars; and the
[co-op role-playing game](#co-op-role-playing-game), for two. Each is one dedicated server and its
clients. The clients are desktop programs; the arena, the race and the role-playing game also have a
[PlayStation 2 client](#playstation-2-client).

`netplay_desktop` is a standalone SDL3 and OpenGL client built with
`P2E_BUILD_EDITOR=ON`. Build the normal desktop configuration to get the
client, server, and fixture generator. The fixture generator cooks the
platformer template with a second robot and generates all art and audio
locally.

## Playtest from the editor

Open an Arena, RPG or Racing template project and turn on **Network** in **Project features**.
From **Play**, choose **Play with 2 clients**. Racing and arenas with the extra player bodies also
support three or four clients. Co-op has two seats. The editor saves and cooks the startup
scene, starts a dedicated server on an available UDP port, then opens the desktop client
windows. Keyboard and mouse control the focused client. Use **Bind IPv4** in the **Play**
menu if you need a specific bind address. The default is loopback.

The **Network playtest** panel shows the number of running desktop clients, the server's
reported state and seated players, tick times in microseconds, and recent process output.
**Stop** closes the playtest server and its clients. A closed client leaves the server and
other clients running. The playtest uses the supplied Arena, RPG or Racing host binaries, which
include the template behaviours. Custom C behaviours require rebuilding the corresponding
host binaries.

## Export and host a dedicated server

Enable **Network** in an Arena, RPG or Racing project. In the editor choose **Export... → Dedicated
server folder...** and select an empty folder. The CLI equivalent is
`p2cook export-server project.p2proj server-folder`. The folder contains the executable
for the host OS, the project's `GAME.PAK`, a commented `server.cfg`, and `README.txt`.
The package uses the startup scene regardless of the scene currently open in the editor.

Run the executable from that folder with `--config server.cfg`. By default it listens on
loopback on UDP port 47800. For remote players, add an `address` setting with the host's
IPv4 address on the intended network, and allow inbound UDP on the configured port. If
players connect across a router, the host may also need UDP forwarding. Share the reachable
address and port with players, and use clients built with the matching PAK. The server
assumes a trusted network and has no player authentication.

Arena hosting supports the [match settings below](#the-arena-server-matches-lobby-and-configuration).
Racing hosting uses the [race lifecycle settings](#networked-race), including `ai` for
computer cars and `grace` for the time remaining after the first finish. The stock racing
project's startup scene links to Sunspur Online, so the same project can be exported with
either of those scenes as its startup scene.
Co-op hosting uses `pak`, `address`, `port`, and `stats` from the same config format and
waits for both players at startup.

## Play on one computer

Connect a gamepad before starting. Run the following from the repository
root, substituting your build directory if needed. This Windows Release
example uses a Visual Studio multi-configuration build.

```powershell
node tools/netplay/desktop-demo.mjs build/Release/netplay_server.exe build/editor/Release/netplay_desktop.exe build/Release/p2e_netgame_tests.exe build/netplay-demo
```

The script prints its run directory, cooks the PAK there, starts the server
on a free UDP port on loopback, and opens two clients. Move the windows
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

All programs default to loopback. Both clients need the same PAK and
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

The programs default to loopback; use `--address` for another. For three or four, give the server
`--players 3` or `--players 4` and start that many clients. The server waits 30 seconds for the
players. The title shows the connection state and which player you are.

| Action | Keyboard | Pad (`--pad N`) |
|---|---|---|
| Move | W A S D | D-pad or left stick |
| Look | Arrow keys | Right stick |
| Jump | Space | South |
| Fire | J or left Ctrl | R1 |
| Swap weapon | Q or Tab | L1 |
| Ready, and restart after a result | Enter | Start |

The keyboard is read only while the client's window has focus. There is no mouse look.

**Matches on a server.** The server's lifecycle is described [below](#the-arena-server-matches-lobby-and-configuration).
Started as above, with a score limit of five and no ready check, it waits for the seats, counts
down five seconds, plays to the limit, shows the result for ten seconds and loads the next match.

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
- A client follows the server to the next map of its rotation (below). A scene its PAK does not
  have is ignored, and the client sits in the old one.

The CTest `netarena` runs the server with two, three and four scripted clients over an impaired
in-process link to the score limit and compares their final scores and entities with the server's.
It also measures prediction, interpolation and shots that were on target in the shooter's view.
Human play, pads, and two computers have not been tried.

**Bandwidth** (UDP payload, from that test): each client takes 6.8 KB/s with two players, 8.2 with
three and 8.6 with four, and sends about 4.5 to 4.9 KB/s.

### The arena server: matches, lobby and configuration

The server runs by itself until it is stopped: it needs no restart between matches. Its lifecycle
is a small machine in `runtime/net` (`p2e/netmatch.h`) that knows nothing of the arena's rules; the
arena only says when somebody has won. States, which every client is told with the time left and
shows on screen:

| State | What happens | Leaves when |
|---|---|---|
| Waiting for players | The map is loaded and the world stands still | At least `min_players` are seated and either every seat is taken or `join_wait` seconds have passed |
| Ready check | Only with `ready=yes`. A seated player presses Start (Cross also counts) | Everybody seated is ready: countdown. Fewer than `min_players` seated: waiting |
| Countdown | `countdown` seconds | It ends: play. A seat that was counted leaves, or too few remain: back to waiting or the ready check. A player who joins during it sends it back to the ready check (or restarts it without a ready check) |
| Playing | The world runs | Somebody reaches `score_limit`, or `time_limit` seconds pass: the leader of the four side scores wins and a tie or no score is a draw |
| Results | The scores and the winner stay on screen `results` seconds | The next map of `rotation` is loaded (a single entry loads the same map again): waiting |

Ready is an ordinary press of Start or Cross over the existing INPUT message, read by the server
from the seat's own input; there is no extra message. A client's ready, name or any text is
bounded input and never decides the result. The wire needs only the lifecycle block in
WORLD_SNAPSHOT ([protocol](NETWORK_PROTOCOL.md#arena-world-snapshot)).

**Seats.** A seat is held by a session. A client that goes silent keeps its seat for the rejoin
timeout (`rejoin`, 15 seconds by default); only then does the server count it as gone. Joining,
leaving and coming back:

- *Between matches* (waiting, ready check, countdown, results): a join takes a seat for the next
  match, and one who joins in the countdown sends it back to the ready check. When a seat is
  given up the ready check or the countdown stops (back to waiting if fewer than `min_players`
  remain). The same client or another takes the seat again.
- *In play*: a player who leaves does not end the match. The seat is held for the rejoin
  timeout with its body standing still; then it is freed and the body is gone. A client that
  reconnects takes a free seat like anybody else (a new session: it is refused as full while every
  seat is held, and does not get its old seat back by right). When nobody is left the match is
  abandoned: the same map is loaded and the server waits again.
- *Late joiners*: somebody who takes a free seat during play is seated at once and watches until
  the script's own respawn gives them a body (within about two seconds). This changes nothing for
  the others, and the scores stay as they are. A seat that nobody holds is not drawn: its player
  is out of the map and its side keeps the score it had.
- Every match starts with the scores at zero.

**Rotation.** `rotation` lists the maps by number: 1 is the startup scene and 2, 3, and so on the
other scenes of the PAK in the order they were cooked. The arena template has two maps, "Foundry
Circuit" and "Cooling Yard". A client loads the scene the server's snapshots name (desktop and
console alike); the PAK must be the same. One entry repeats.

**Configuration.** Either flags or a file with `--config server.cfg`; a flag wins over the file.
The file is lines of `key=value`, `#` starts a comment, at most 4096 bytes; a bad file stops the
server with a message that names the line (`line 3: players is 1 to 4`). Nothing in it or on the
command line names a command or a script, and the server has no administration interface.

| Key | Flag | Meaning | Default |
|---|---|---|---|
| `address`, `port` | `--address`, `--port` | Where to listen | loopback, 47800 |
| `players` | `--players` | Seats, 1 to 4 | 2 |
| `min_players` | `--min-players` | Seated players needed for a match | all seats |
| `rotation` | `--rotation 1,2` | Up to eight map numbers | 1 |
| `score_limit` | `--score-limit` | 1 to 99 | 5 |
| `time_limit` | `--time-limit` | Seconds, 0 for none | 0 |
| `ready` | `--ready yes` | Ready check | no |
| `countdown`, `results` | `--countdown`, `--results` | Seconds | 5, 10 |
| `join_wait` | `--join-wait` | Seconds before a partly filled server goes on, 0 waits for every seat | 0 |
| `rejoin` | `--rejoin` | Seconds a silent client keeps its seat, 3 to 3600 | 15 |
| `stats` | `--stats` | Seconds between summary lines | 30 |
| `log`, `log_bytes` | `--log`, `--log-bytes` | Log path and size cap, 4096 bytes to 64 MiB | none, 1 MiB |
| `pak` | `--pak` | The game data | |

With `--config` the server waits for players for ever (`--join 0`). A path is plain text: no
control character, quote, shell operator or leading `-`.

**Log.** With `--log path` the server writes timestamped lines (UTC and time since start) to the
file: start, the settings in force, each join and leave and why, each match's start and end with its
scores, the rotation, and every `stats` seconds a summary: tick time p50, p95, p99 and worst in
microseconds, bytes per second each way in total and per seat, datagrams lost, refused and bad, and
the server's memory. It never names a player's address. The file is capped: at half of
`log_bytes` it becomes `path.1` and a fresh file starts, so the two never hold more than the cap.

**Measured** (real UDP on one computer, two bot clients, score limit 2, 9 matches over two maps):
tick time p99 about 130 microseconds, 8.2 MiB of memory, about 6.4 KB/s to each client and 4.5 KB/s
from it. The same match in the PlayStation 2 emulator: [testing](TESTING.md#network-client-on-pcsx2).

**Not covered:** teams, a listen server, a server directory or browser, and any administration over
the network. Humans on pads and two computers have not been tried.

## Networked race

Two to four cars race Sunspur Circuit, the [racing template](GAMEPLAY.md#sunspur-circuit), three laps, on a dedicated
server, and then the next track. `netplay_racing_server` alone decides where every car is, the
checkpoints, laps, order, finish and results; the clients send only controls (throttle, brake, steer,
handbrake) through INPUT ([protocol](NETWORK_PROTOCOL.md#race-snapshot)). The server runs no script: its
rules are in C (`runtime/net/src/netrace.c`), on the engine's vehicle step and race rules, which are
the same code as the single-player game's.

```powershell
$project = "build\sunspur"
.\build\Release\p2cook.exe new $project "Sunspur Circuit" racing
.\build\Release\p2cook.exe cook "$project\project.p2proj" build\GAME.PAK
.\build\Release\netplay_racing_server.exe --pak build\GAME.PAK --players 2 --ai 2 --port 47800
.\build\editor\Release\netplay_racing_desktop.exe --pak build\GAME.PAK --port 47800          # a person: W S A D, space, return
.\build\editor\Release\netplay_racing_desktop.exe --pak build\GAME.PAK --port 47800 --pattern drive  # by itself
.\build\Release\netplay_racing_bot.exe --pak build\GAME.PAK --port 47800                       # a client with no window
```

**The template.** A racing project has two scenes. The startup scene, "Sunspur Circuit", is the
single-player race and is unchanged. "Sunspur Online" (`scenes/online.p2scene`, same track) is the
networked one: four cars that a script drives, four chase cameras, and a HUD with the lap, the position
of N, the lifecycle line (waiting, press X when ready, race starts in n, results) and the results. The single-player
scene leads to it by a switched-off, far-away trigger, as the arena's two maps lead to each other, so
that cooking the project cooks both. The server and every client play the first race scene of the PAK
(a scene whose cars are all script-driven; the number in `rotation` counts those scenes only). A
client's view runs one script behaviour, `netdirector`; the wall-stall rule of the single-player script is not
used online. For a PlayStation 2 client of the race, set the project's startup scene to `scenes/online.p2scene`
and add the Network feature ([below](#playstation-2-client)).

**Cars and seats.** Car n is seat n's; the computer's cars (`--ai 0..3`, `players + ai` at most 4)
follow the seats and fill the grid only because the server was told to. They drive with the engine's computer
driver, at the skill the scene gives them. A seat that nobody holds when the race begins has no car in it.

**The lifecycle** is the arena's ([the table](#the-arena-server-matches-lobby-and-configuration), same
`netmatch` machine, same flags and file):

| State | What happens | It ends when |
|---|---|---|
| Waiting for players | The track is loaded and the cars stand on the grid, held | `min_players` are seated and every seat is taken or `join_wait` has passed |
| Ready check | Only with `ready=yes`: Start or Cross | Everybody seated is ready |
| Countdown | The cars are held (no control: they do not move, the race clock does not run) | `countdown` seconds pass |
| Racing | The cars have control. Three laps | The first car is home, and every person still racing has finished or `grace` seconds (20) pass; or `time_limit` |
| Results | Every car stopped; the order stays on screen | `results` seconds: the next track of `rotation` (one entry repeats the same track), waiting |

The order is: whoever finished, by finishing time; then by distance raced. A finished car stops at the line and
leaves the track 3 seconds later. Results go to every client in the same snapshots, so what the console shows
is the server's: place, laps and finishing time of each car.

**Leaving and coming back** (the arena's rules for seats, and for a car):

- *Waiting, ready check, countdown, results*: a leaver's seat is held for `rejoin` (15 s), then freed. The same client or
  another takes it for the next race; a join in the countdown goes back to the ready check as in the arena.
- *Racing*: the seat is held for `rejoin` while its car coasts to a stop on its last commands (repeated for
  about a quarter of a second, then neutral). Then the seat is freed and **the car is out**: it leaves the track,
  is not counted in the finish, and is listed out in the results. A computer does not take over a person's car. A
  client that comes back takes a free seat, and **watches until the next race**: it has no car this one (the
  screen says so). A person who finished before leaving keeps the finishing time.
- When nobody is left the race is abandoned: the same track is loaded and the server waits again.
- The race never waits for a car that is out. If every person left, it is abandoned; if only computer cars are
  racing, it is not.

**What the player sees** (the policy):

| | |
|---|---|
| Own car | Predicted at the fixed 1/60 s step with the engine's own vehicle step (`p2e_vehicle_advance`: the track, gravity, not other cars). A snapshot restores the own car's state and runs the commands the server has not yet answered again (`P2E_NETRACE_REPLAY_MAX`: 24, 0.4 s). More than 24 unanswered (a round trip over about 350 ms): the car is drawn from the snapshot, like the others, until the commands catch up |
| Correction | Up to 2.0 m and 0.6 rad it is blended away, 15% a tick (about 90% gone in a quarter of a second); more is taken at once |
| Other cars | Drawn 8 ticks (133 ms) behind the newest snapshot, between the two that surround that time, so that one lost snapshot leaves two to go between. A car that was put somewhere else (the serial changed, or a jump over 6 m) is not drawn on the way |
| Hit by a car it was not predicting | The prediction ignores other cars, so the player's car goes on as if free until the next snapshot says otherwise: that is at most a snapshot interval (67 ms) and the one-way delay after the server's collision. Then the car is moved to where the server put it; a shove up to 2 m is blended in about a quarter of a second, a larger one jumps. The server's version of the contact is always the one that stands |
| Race fields | Lap, position, finish and times are taken from the newest snapshot, not interpolated |
| History | The commands are kept in a ring of 64 ticks; the snapshots in a ring of 8. Nothing is allocated in play |

Each client sends about 4.6 KB/s and takes 3.6 KB/s with four cars (15 snapshots a second of at most 238 bytes).

**Keys.** The arena's table applies where the key means something (`score_limit` does not), and:

| Key | Flag | Meaning | Default |
|---|---|---|---|
| `ai` | `--ai` | Computer cars after the seats, 0 to 3 (`players + ai` at most 4; the server refuses more) | 0 |
| `grace` | `--grace` | Seconds the rest have after the first finish, 1 to 600 | 20 |
| `rotation` | `--rotation` | Race scene numbers (the PAK's networked race scenes only), up to eight | 1 |

`--check n` writes a block of what the server publishes every n ticks (n a multiple of 4), and `netplay_racing_bot --check n`
what it took, for [`soak.mjs` and `hostile.mjs`](TESTING.md#long-and-hostile-network-runs). The server
prints the order of each race it ends (and writes the last one to `--result`).

**Not covered:** teams, rubber banding, items, split screen, a listen server, a server browser and
authentication. The race has been played by scripted clients only: no person has driven it over the network.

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

Two things seen in the M-051 PCSX2 runs:

- The arena client then replayed up to 64 commands for each snapshot. Several snapshots could
  arrive in the same frame. The worst measured frame took 16.1 of 16.7 ms. M-053 changed the PS2
  replay policy.
- In one of two 30-minute arena runs the console twice received nothing for 5 to 11 s on a clean
  network, said the server had stopped answering and connected again. The datagrams it had been
  sent arrived afterwards in one burst. The cause remains undetermined.

Two repeat runs at reader priority 120 covered 199,800 reported connected frames. One
unplanned gap coincided with a USB storage reset and a 47-second wall-clock gap in the
emulator. A subsequent run with the host and EE counters captured the planned interruptions
and their reconnects across 101,400 connected frames. M-054 remains open.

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
loopback. Replace `HOST_IPV4` below with the host's address on the game network. Both sides need the same game data, so cook the project the console build comes from.
This is the arena; for the role-playing game use `netplay_rpg_server` and `netplay_rpg_desktop`.

```powershell
build/Release/netplay_arena_server.exe --pak build/arena/GAME.PAK --address HOST_IPV4 --port 47800 --join 0
build/editor/Release/netplay_arena_desktop.exe --pak build/arena/GAME.PAK --address HOST_IPV4 --port 47800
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
server=HOST_IPV4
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
computer's LAN address: the Sockets device does not reach loopback.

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
| Waiting for players / Press Start when ready / Match starts in N / Time / Results | The arena server's lifecycle (above) |
| The server stopped answering | Nothing for 3 seconds. Start connects again |
| The server changed scene | Both clients follow, the arena to the next map of its rotation |

Start or Cross retries where the screen says so, and is the ready button of a server with a ready
check. On a server that runs its own lifecycle (all arena servers now) the next match starts by
itself; a server of the old classic mode (tests only) restarts a finished match on Start. A link that drops for a moment and returns needs nothing.

### Behaviour and limits

- Held input goes out at 60 Hz. The socket is nonblocking, at most 64 datagrams are taken a frame,
  and the protocol drops anything malformed or unexpected.
- The arena replays local movement once per frame from the newest accepted snapshot, with at most
  24 steps and a 4 ms deadline checked before starting each step. When a replay exceeds its
  budget, the console immediately shows the newest authoritative pose and keeps sending input.
  Local movement and look respond to snapshots until prediction resumes at a snapshot whose
  replay fits. The party game has no prediction.
- Sounds the views ask for are played. Jump and movement sounds are not replicated.
- A scene with first-person players is the arena's; a startup scene of the networked race (vehicles,
  all script-driven) makes the console the race's client ([below](#the-racing-game-on-the-console));
  any other needs a second 2D player in every level, as the role-playing template has, or the
  game stops at start with a message.
- Starting a game from a launcher that keeps its own network stack running (ps2link) is not
  supported.

### The racing game on the console

Set the racing project's `startupScene` to `scenes/online.p2scene` (the cooked PAK holds both
scenes) and turn **Network** on with the 3D and vehicle features. The staged build then defines
`P2E_NET_RACE`: the race client (`runtime/net/src/netrace.c`) is linked in place of the arena's
client, prediction, interpolation and lag compensation, and nothing of the arena is in the ELF.
Start `netplay_racing_server` as above, on the computer's LAN address, and set `NETWORK.CFG` as
for the arena. The console reads the same ready check, countdown, race and results as the desktop
client; Start or Cross is its ready press.

The console predicts its own car at 1/60 s with the vehicle step, replays at most 24 unanswered
commands and draws the other cars 8 ticks behind, as in the table above. In PCSX2, with the relay at 10% loss,
40 ms delay and 20 ms jitter and a desktop client, a bot and a computer driver in the other seats:
a replay cost at most **506 us in a frame** (13 steps; the bound of 24 would be about 0.9 ms by the same
figure) against the 8 ms asked, the worst whole frame was 6.6 ms, none of 11,768 was late, and the
console's places, laps and finishing steps in two races were those of the server
([figures](BENCHMARKS.md#network-racing-m-056), [memory](MEMORY_BUDGETS.md#network-racing-client-m-056)).
This is an emulator measurement; no console has run it and nobody has played it.

`node tests/emulator/network.mjs` runs both games in PCSX2 against their servers
([testing](TESTING.md#network-client-on-pcsx2)). CTest `netconfig` covers the settings file and
`netplay_client_states` the client's states and two clients against the server over an impaired
in-process link.
