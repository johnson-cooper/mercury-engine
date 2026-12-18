# Playtest and host a networked game

Use an Arena, RPG or Racing project. Start on one computer with the bundled host and clients.

## Steps

1. Enable **Network** under **File > Project features**.
2. Choose **Play > Play with 2 clients**. Switch focus between the two windows. The **Network playtest** panel shows seated players, state and recent server output.
3. Open **Play > Network replication inspector**. Compare snapshot sizes across seat counts and look for live server counters. Racing and compatible Arena projects offer up to four clients. RPG co-op has two seats.
4. Stop the playtest and choose **Export... > Dedicated server folder...**. Open the generated README and `server.cfg`. Launch from the exported folder using the README's command.
5. Keep first tests on loopback. The default UDP port is 47800. On a trusted network, set the listening interface and port to suit your host and use matching game builds on each client. The server has no player authentication.

## Common mistakes

When changing scripts, remember the supplied desktop host and client binaries contain the stock behaviours. An edited C behaviour requires matching rebuilt binaries.

## Verification

**Verified with** the installed Mercury editor and cooker at `6a2a8be`: exported the racing server, checked its generated files
and ran the installed editor's two-client playtest with the inspector open. Also started the
packaged server with its configuration and verified it listened on loopback. Remote connections
remain to be rerun. PS2 network coverage is tracked in
[development status](development-status.html) and was tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Hosting configuration and game modes](networking.html#export-and-host-a-dedicated-server)
