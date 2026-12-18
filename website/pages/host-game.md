# Playtest and host a networked game

Mercury networks Arena, RPG and Racing projects with a server that owns the rules and clients that send input. In
this walkthrough you run two local clients, read the replication inspector, export a dedicated server and
connect to it.

Use a fresh Arena, RPG or Racing project. The supplied desktop host and client binaries contain the stock
behaviours; an edited C behaviour needs matching rebuilt binaries.

## 1. Enable the Network feature

1. Create the project, for example **Foundry Practice** from **Arena shooter (sample)**.
2. Choose **File > Project features** and enable **Network**. Save with **Ctrl+S**.

## 2. Play with two clients

1. Choose **Play > Play with 2 clients**. The editor starts the local server and two client windows.
2. Switch focus between the windows. Each window's input drives its own player.
3. Open the **Network playtest** panel. It shows seated players, state and recent server output.
4. Move in one client and watch the other's view. Fire in Arena and check hits register for both.
5. Racing and compatible Arena projects offer up to four clients; RPG co-op has two seats.
6. Stop with **Play > Stop** or **Esc**.

## 3. Read replication

1. Open **Play > Network replication inspector**.
2. Compare snapshot sizes across seat counts and read the live server counters.
3. Use it to see what the profile sends and its estimated packet sizes before you add entities.

## 4. Choose the interface

**Play > Bind interface** chooses what the playtest server listens on. Keep first tests on loopback. The default
UDP port is 47800.

## 5. Export a server

1. Stop the playtest.
2. Choose **Export... > Dedicated server folder...** and pick an empty folder, or run:

```text
p2cook export-server <project>/project.p2proj <empty-folder>
```

3. The folder contains `GAME.PAK`, the server executable for the game profile, `server.cfg` and a README. An
   export of the stock racing project exited 0 and produced exactly these.
4. Open the README and `server.cfg`; see [Dedicated server configuration](server-settings.html).

## 6. Launch it

1. From the exported folder run the command in its README.
2. Connect a client to the machine's address and port. Use matching game builds on every client.
3. On a trusted network set the listening interface and port. **The server has no player authentication.**

## 7. Limits to remember

| What | Detail |
|---|---|
| Seats | Arena and Racing up to 4; RPG 2 |
| Protocol | UDP, default port 47800 |
| Authority | The server judges shots and rules; clients show snapshots |
| View behaviours | A client's view behaviour receives neither rule timers nor queued events |

## Common mistakes

| What you see | What to check |
|---|---|
| **Play with 2 clients** unavailable | Enable **Network** and check the startup scene. |
| Client cannot connect | Port, interface and firewall; matching build. |
| Edited script ignored in the playtest | Host binaries are stock; rebuild them. |
| Snapshots too large | Check the inspector, reduce replicated entities. |

## Verification

**Verified with** R-081 and R-083 editor and network evidence. For this page the installed `p2cook export-server`
on the stock racing project exited 0 and generated `GAME.PAK`, the racing server, `server.cfg` and a README, and
the installed editor ran `--show replication --play-clients 2` with a capture (exit 0). Launching the exported
server separately and connecting remote clients were not run. See [multiplayer for game makers](net-concepts.html).

## Next

[Multiplayer reference](networking.html).
