# M-049 progress

## Done

1. **Prediction.** Wire 2.0 (version bytes, per-actor state a client can replay from, 1 to 4
   actors, 48 variables; a 1.0 HELLO is answered with a 1.0 REJECT). `p2e/predict.h` replays the
   unapplied commands with `p2e_actor_move`. `netarena` CTest reports agreement and corrections.

2. **Interpolation.** `p2e/interpolate.h`: other actors and replicated entities drawn 8 ticks
   (133 ms) behind the newest snapshot; not across a respawn, a teleport or a jump.

3. **Lag compensation.** `p2e/lagcomp.h`. INPUT byte 5 (`view_lag`) is how far behind its tick
   the client was looking; the server holds it to [acknowledged snapshot - 16, acknowledged
   snapshot] and rewinds at most 30 ticks (500 ms). Only a person's rifle ray is compensated
   (`p2e_actor_hitscan`); drones and pulse bolts are not. `netarena` CTest: server tests
   (claim bounds, limit, teleport, static wall, moving door) and, over the impaired link,
   40 of 40 shots on target in the view hit with compensation, 1 of 40 without.

4. **Four players.** `p2e_actors` holds four (`p2e_actors_add` for the third and fourth, first
   person only; the 2D game stays at two, `P2E_NETGAME_PLAYERS`). The arena template has a third
   and fourth player, disabled like the guest, and their bodies and HUD. Server `--players 1..4`;
   desktop and PS2 client bind all four; `NETWORK.CFG` takes `actor3=`, `actor4=`. The projectile
   mailbox moved to variables 48 to 63, sides 2 and 3 to 29 to 46. `netarena` CTest plays 2, 3
   and 4 players to a result and prints bytes/s per client. CTest Release 42/42.

## Next

Docs, PCSX2, ASan, full suite.

## Uncommitted

Nothing.

## How to check

`cmake --build build --config Release`, `ctest --test-dir build -C Release`,
`build\Release\p2e_netarena_tests.exe` for the figures. PS2 build not yet tried.
