# Multiplayer for game makers

Start with the stock Arena, RPG or Racing project and the [local host walkthrough](host-game.html).

## 1. Decide who owns each rule

Keep results such as scores, item changes or lap positions on the server. Clients send input.
The server simulates the rules and sends snapshots. Client views use those snapshots to draw
the world and can predict local movement where the game supports it.

## 2. Separate shared state from presentation

Use shared state for facts that must agree across windows. Use client view behaviours for what
one player hears or sees. In the stock RPG the server owns dialogue and turn state. In racing it
owns the race result. In the Arena it owns hit results and scores.

## 3. Check network cost

Try two local clients first and read the replication inspector. Open a compatible project with
more seats and compare the estimated snapshot. Measure with the supported clients and server
running before increasing how much state changes per step.

## Common mistakes

Loopback exercises the processes and protocol. The engine's controlled bad-link tests cover
delay and loss under the conditions recorded in development status. Hosting on a trusted network
still requires matching packages and a reachable UDP port.

## Next

[Server settings](server-settings.html) and [test coverage](development-status.html).
