# M-050 Network co-op role-playing slice: progress

Worker: Claude (claude-sonnet-5-5, effort high). Base: 40d9f5c.

## Done
- Wire: `PARTY_SNAPSHOT` (kind 9) in `runtime/net` (codec, session send/receive, server idle time).
- Runtime: `P2eWorld.follow`, `p2e_actor_menu_update`, `p2e_actor_inside`, party variables.
- `runtime/net` `netplay` drives either game through `P2eNetPlayGame`; `netparty` is the server and client.
- Co-op rules in `samples/rpg/scripts/rpg.c`; template adds the partner body and co-op text.
  `core.rpg` passes with unchanged lines.

## Next
1. Server, desktop client and bot in `tools/netplay`.
2. CTest over an impaired link (`tests/unit/net/test_netparty.cpp`), codec golden bytes.
3. PS2 client (`runtime/ps2`), `network` without `3d` (staging, features).
4. PCSX2 check, suite, ASan, documents, report.

## Not yet checked
Nothing of the two-player path has run. No PS2 build since the change. No hardware.

## Check
`cmake --build build --config Release` then `ctest --test-dir build -C Release -R core.rpg`.
