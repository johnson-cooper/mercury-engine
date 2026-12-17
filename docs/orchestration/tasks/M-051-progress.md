# M-051 Network stress and impairment: progress

## State

Started. Base `fbd5267`. Baseline MSVC Release build in `build/` (no warnings).

## Next

1. Headless scripted client (`tools/netplay/bot.c`) over `p2e/netplay.h`, checkpoint and
   percentile output in the two hosted servers, impairment relay (`tools/netplay/relay.mjs`).
2. 30-minute desktop session script for both games.
3. Hostile traffic script; ASan server.
4. PS2 soak mode in `tests/emulator/network.mjs`.

## Faults found so far

- By reading `session.c`: HELLOs with the right fingerprint from as many ports as there are
  seats hold every seat for 10 s, so an honest client is refused while such traffic goes on.
  Test and fix pending.
