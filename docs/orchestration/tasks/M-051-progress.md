# M-051 Network stress and impairment: progress

## State

Base `fbd5267`. Baseline on it: MSVC Release without warnings, CTest 43/43.

Done: HELLO-flood fix with its test (`session`), tick-time and checkpoint output in the hosted
servers, headless client `netplay_*_bot`, relay and long session (`tools/netplay/soak.mjs`),
hostile script (`tools/netplay/hostile.mjs`), PS2 long run (`network.mjs` with
`P2E_NETWORK_SOAK`), private PCSX2 instance set up.

Running: 30-minute desktop session, `build/soak30` (log `build/soak30.log`).

## Next

1. Read `build/soak30/report.json`.
2. `hostile.mjs`, then again with `--servers build-asan` (build only the two servers there).
3. PS2 long run, co-op, then arena if time allows.
4. CTest, ASan, figures and documents.

## Faults found so far

1. HELLOs with the right fingerprint from as many ports as there are seats held every seat for
   10 s, so an honest client was refused while they came. `session.c`; `test_half_open` fails
   before the fix (`test_session.c`, "decode(welcome).kind == P2E_NET_WELCOME").
