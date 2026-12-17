# M-049 progress

## Done

1. **Prediction.** Wire 2.0 (version bytes, per-actor state a client can replay from, 1 to 4
   actors, 48 variables; a 1.0 HELLO is answered with a 1.0 REJECT). `p2e/predict.h` replays the
   unapplied commands with `p2e_actor_move`. `netarena` CTest reports agreement and corrections.

2. **Interpolation.** `p2e/interpolate.h`: other actors and replicated entities drawn 8 ticks
   (133 ms) behind the newest snapshot; not across a respawn, a teleport or a jump.

## Next

3. Lag compensation. 4. Four players. Then docs, PCSX2, ASan, full suite.

## Uncommitted

Nothing.

## How to check

`cmake --build build --config Release`, `ctest --test-dir build -C Release`,
`build\Release\p2e_netarena_tests.exe` for the figures. PS2 build not yet tried.
