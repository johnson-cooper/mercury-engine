# M-051 Network stress and impairment: progress

## State

Base `fbd5267`. Baseline on it: MSVC Release without warnings, CTest 43/43.

Done: HELLO-flood fix with its test (`session`), tick-time and checkpoint output in the hosted
servers, headless client `netplay_*_bot`, relay and long session (`tools/netplay/soak.mjs`),
hostile script (`tools/netplay/hostile.mjs`), PS2 long run (`network.mjs` with
`P2E_NETWORK_SOAK`), private PCSX2 instance set up.

Desktop long session: PASS, `build/soak30` (13 stretches, both games, no state differed).
Hostile run: PASS on MSVC Release (`build/hostile`) and against address-sanitizer servers
(`build/hostile-asan`, build tree removed afterwards).

Running: PS2 long run, co-op, 30 minutes. Log `build/ps2-soak-coop.log`; output folder is the
`runtime/ps2/build/network-*` that the log's first line names. Stop with Ctrl+C, then
`node tools/emulator/pcsx2-instance.mjs stop`.

## Next

1. Read `soak-coop.json` in that folder; arena the same way.
2. The ordinary `network.mjs` checks once (the drivers changed).
3. CTest, ASan, figures and documents.

## Faults found so far

1. HELLOs with the right fingerprint from as many ports as there are seats held every seat for
   10 s, so an honest client was refused while they came. `session.c`; `test_half_open` fails
   before the fix (`test_session.c`, "decode(welcome).kind == P2E_NET_WELCOME").
