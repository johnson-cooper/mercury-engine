# M-028 independent review of M-012

Reviewed `4784fda242a74d5a13f74143fd6292b32c048591` against parent
`093018599df6267a00b601f3ee4054a3346c2765`, the M-012 brief and worker report in this
directory, and `docs/NETWORK_PROTOCOL.md` with D-019. The review branch started clean.

## Disposition

Return M-012 for the two client correctness fixes and directed regressions. The Windows
loopback acceptance run passed. The fixed latency limit is within M-012's one-machine
scope. No engine or test changes are included in this review.

## Findings, highest severity first

1. **Medium | Clock corrections change which ticks carry old input.**
   [netgame.c:227](../../../runtime/net/src/netgame.c#L227) changes `input_tick` while keeping
   the history. The next INPUT attributes each history sample to consecutive ticks before
   the new tick. For example, start from snapshot 100, sample CROSS at tick 106, then
   accept snapshot 106 and sample neutral. The next INPUT carries neutral at 112 and
   the old CROSS at 111. The probe observed exactly those values. If the server has no
   earlier command for 111, that input can cause a late press. A backward reset also
   assigns history samples to different ticks. Clear history whenever a reset changes
   the tick, or retain tick tags and send only the contiguous suffix that has the
   advertised tick numbers. Test both reset directions with distinct samples, including
   a held-to-released transition. The existing reset test requires a count of four
   after each reset and checks no sample-to-tick correspondence.
2. **Medium | Scene change can stop the client before actor validation.**
   [netgame.c:248](../../../runtime/net/src/netgame.c#L248) accepts the presence of a
   different scene asset ID as a reason to set terminal status before the actor checks.
   Start with a valid snapshot, advance its tick, substitute the fixture's second scene
   ID and keep the first scene's two actor IDs. The probe observed
   `SCENE_CHANGED` with zero mismatches. The normal CLI turns that status into exit 3.
   Validate both slot identities against the named destination scene before changing
   status, and test that only a valid transition stops the client. The contract permits
   stopping on a scene change and requires checking the snapshot actor identities. This
   concerns a broken bound peer in the controlled LAN profile.
3. **Low | Malformed host options and scripts can pass parsing.**
   [client.c:32](../../../tools/netplay/client.c#L32) accepts an invalid final line when
   the last read already set EOF. It also allows extra tokens and partial axis pairs
   because it accepts any conversion count from two through six. For a Windows
   reproduction, run the client with `--script` pointing to a file containing exactly
   `junk` without a newline and pass a missing PAK. It reaches the missing-PAK error.
   [host.h:170](../../../tools/netplay/host.h#L170) likewise lets
   `--seed 18446744073709551616` reach PAK loading because it ignores conversion
   overflow. `--address 127.0.0.-4294967295` also reaches PAK loading on MSVC.
   Require complete range-checked tokens and distinguish parse failure from successful EOF.
   Both programs also ignore write errors reported by `fclose(out)` on `--result`.
4. **Low | The SNAPSHOT tests miss stale and ambiguous receive-window rejection.**
   The directed session tests cover duplicates for both game kinds. The SNAPSHOT-only
   duplicate filter mutant passed the entire session suite. Extend the delivery tests
   for both game kinds to exercise 32-tick-old acceptance, 33-tick-old rejection,
   half-range rejection, in-window reordering, wrap and unchanged state on rejection.
   Existing window unit and handshake tests still provide shared helper coverage.

## Session, queue and program checks

- The established receive paths check endpoint, session, phase, direction and ACK head
  before the sequence recorder and check its result before updating idle time or
  publishing outputs. The game performs independent tick and identity checks after
  session receipt. A session-valid packet with no usable game sample can refresh idle
  time under this split. Legacy receive calls still process control only. The handshake
  diff keeps the original deadline, retry, duplicate WELCOME and ACK_ONLY behavior.
  The client and server share the wrap-aware ACK-head rule. A successful gameplay send
  advances the appropriate counter, including wrap to zero. Failed sends leave it
  available for reuse. The test suite exercises control flow around both send wraps.
- For each of up to four samples, unsigned subtraction classifies the tick against the
  inclusive 32-tick window. Modulo indexing stays collision-free inside that window,
  including at wrap. The queue bit enforces first-command-wins, is consumed once, and
  is cleared with the last held input and gap state on a slot ownership change. Slot
  counters are cumulative by design. The gap test covers the 15 held ticks without new
  edges, the next neutral tick, and a later fresh press. The expiry/rejoin test confirms
  a different session can use the expired slot. The actor test checks the first press
  after a neutral step on reuse.
- Packet draining and tick catch-up are capped at 256 and five per pump. Both pumps sleep
  between iterations. The server has a 30-second join deadline and a one-second final
  snapshot linger. The client port-file wait is ten seconds and finite runs have a
  wall-clock deadline as well as session expiry. Zero-tick operation is open-ended by
  design. A persistent socket error is counted and retried within the drain budget.
  PAK and arena storage, the script table, actor IDs and sessions are bounded.
- The desktop CMake diff places UDP and netgame in separate targets with no new offline
  dependency. The diff adds no PS2Build inputs. This review used a Windows host build
  with the editor off. Editor and PS2 symbol checks in the implementation report were
  not rerun here. Emulator, WSL and console testing were outside this review.

## Fixed command lead

The independent in-process probe kept the seed at 1234, used zero loss and duplication,
and replaced the transport delay with a constant on both legs. Over 600 server ticks,
three ticks one way applied 590 commands per slot. Four, six and ten ticks one way
applied zero per slot. At four ticks, each slot counted 2360 old samples. Four ticks each
way is about 133 ms RTT at 60 Hz. The observed cutoff depends on the fixture's scheduling phase. The server can move on between snapshot capture and command
arrival, and startup and clock corrections target only six ticks beyond the captured tick.

The smallest sound extension for a known imperfect link is a bounded configurable
snapshot-relative lead, sized in ticks for the expected round trip plus scheduling and
jitter margin. Use it consistently for startup and correction, preserve the server's
0..31 arrival window, and correct history as in finding 1. Test both the upper queue
bound on a fast path and successful input on the slower path. For automatic adaptation,
a bounded sequence-to-send-time ring and validated recent ACKs can estimate RTT, with
allowance for snapshot cadence and settling. No wire format change is needed. M-012
requires real loopback UDP with loss and specifies no WAN latency target.

## Reproduction and results

From a separate directory, extract `git archive --format=zip 4784fda`. From that source
directory with Windows CMake and MSVC 19.44, run:

```powershell
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 -DP2E_BUILD_EDITOR=OFF
cmake --build build --config Release --parallel 1
ctest --test-dir build -C Release --output-on-failure
```

All 24 tests passed. The build produced MSB8029 because the review used a temp-directory
build tree. It produced no compiler warnings. The real UDP run reached tick 360 and
all three processes reported the same actor positions. Each slot applied 350 commands
with zero repeats or neutrals. Simulated drops were 20, 35 and 52 for server, client 0
and client 1. The directed in-process suite reported 225/241 repeats and 2/5 neutral
ticks in its 60% loss phase.

The focused game probes used the existing fixture from `test_netgame.cpp`. For
findings 1 and 2, initialize its Server and Client, take a valid server snapshot as
tick 100, sample CROSS, advance the snapshot to 106, and sample neutral. Then set the
snapshot tick to 107 and its scene to `data.otherScene`, preserving the old actor IDs.
For latency, use the existing Match with the fixed per-leg delays above in place of
`Net::launch`'s jitter expression and print per-slot applied and old samples after
`run(600)`.

Each mutation was made independently in the source archive. Rebuild
`p2e_session_tests` or `p2e_netgame_tests` with the same build command plus
`--target <target>`, then run CTest with `-R '^session$'` or `-R '^netgame$'`.

| Mutation | Result |
| --- | --- |
| Skip endpoint equality for INPUT only in `server_receive` | Session failed on wrong-endpoint delivery. |
| In the SNAPSHOT branch of `client_receive`, reject only `P2E_NET_DUPLICATE` from the recorder | Session passed. |
| Disable the duplicate queue-bit branch in `p2e_netgame_server_input` | Netgame failed on duplicate counts and held state. |
| Change the D-019 repeat comparison from `<` to `<=` | Netgame failed on neutral state and counts. |
| Disable same-scene actor-ID equality in `p2e_netgame_client_snapshot` | Netgame failed on actor mismatch and state. |

After restoring the mutations, the targeted session and netgame tests passed 2/2.
After restoring the latency probe, rebuilding the fixture and rerunning CTest with
`-R '^(session|netgame|netplay)$'`, all 3 passed.
Logs and scratch probes are under `%TEMP%/mercury-M028-4784fda`. The startup
orchestration check reported stale shared worker and code-sync records in this historical
review checkout. Record reconciliation belongs to the integration coordinator.

## Follow-up dispatch

Starting from the clean review head `916659f` over `4784fda`. The follow-up
addresses all four findings and keeps the existing protocol and command lead.
The serial Windows build will use `%TEMP%/mercury-M028-fix-build`. Next, implement
the client fixes, strict host parsing and directed delivery tests.

Implemented the first pass in the follow-up worktree. Destination rosters are
checked with the existing actor binder during client initialization and use
the same caller arena as the startup world. The initializer now takes that
arena and the PAK directly. Resets clear the redundant sample count, the host
parser checks complete tokens and reports result output errors, and the
delivery regression runs the same directed sequence cases in both directions.
Next, finish the serial editor-enabled MSVC build, run full CTest and compile
the networking C sources with strict GCC flags.

### Follow-up results

Implementation `54b99e7` resolves the four findings:

1. A clock reset clears the INPUT history count so the next packet contains
   only the newly sampled command. Subsequent packets rebuild the consecutive
   history. Tests exercise forward and backward jumps with distinct held
   samples and a CROSS release on the new tick. The command lead is unchanged.
2. Client initialization reuses the caller's arena to bind candidate scene
   rosters with the server's actor selection rule, then leaves the startup
   world initialized. The roster stores dense indices and costs 4096 bytes
   per client. The initializer now takes a PAK and arena, and both repository
   callers use that interface. The regression rejects a previous scene's
   actor, an unrelated destination entity and swapped roles, then accepts the
   genuine transition. Invalid transitions leave the accepted tick unchanged.
3. Numeric, address, script and port-file parsing require complete bounded
   values. A malformed final line fails even without a newline. Script
   boolean success is tied to clean EOF and closing the input file. Both
   programs check result-file output and close errors. The CLI test exercises
   overflow, signs, token counts, junk suffixes and valid numeric boundaries.
4. The INPUT and SNAPSHOT delivery tests cover sequence wrap and reordering,
   accepting an unseen sequence 32 old, then rejecting its duplicate, a
   sequence 33 old and a half-range delta. Rejections preserve the entire
   session object, the output buffer and the server's slot output. No receive
   implementation changes were necessary.

Verification from the review worktree:

- Windows MSVC 19.44 x64 Release with the editor enabled. Configured with
  `cmake -S . -B <build> -G "Visual Studio 17 2022" -A x64` and the pinned
  dependency source directories from the local integration and server build
  caches. Ran `cmake --build <build> --config Release --parallel 1` and
  `ctest --test-dir <build> -C Release --output-on-failure`. All 27 tests
  passed. MSBuild reported MSB8029 for using a temporary build directory and
  emitted no compiler warnings. Both clients matched the server at tick 360
  with 10% simulated loss. Each slot applied 350 commands with zero repeats
  and neutrals in that run. The seeded jitter test applied 589 and 586
  commands with one and four repeats, respectively, after history clearing.
- GCC 15.3.0 from MSYS2 compiled all six networking C files, both netplay
  programs and both networking C test files using
  `-std=c99 -Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion -Wno-sign-conversion`
  with the runtime and net include directories. Both resulting codec and
  session test executables passed.
- Linked the GCC host programs with the portable runtime and ran the netplay
  CMake test script using those binaries. A scratch copy enabled the
  `/dev/full` block explicitly because the Windows CMake runner cannot see
  the MSYS2 device. The script passed, and a direct two-process check also
  confirmed that both programs reported the output error and exited with
  status 1. The native MSYS2 CMake executable failed to start, so this run
  used Windows CMake.
- Build logs, CTest output and MSYS2 close tests are under
  `%TEMP%/mercury-M028-fix-build`. The protocol, packet layout, command lead
  and common runtime have no changes in this branch. Shared orchestration
  records still need reconciliation on the integration branch.

All four findings are addressed. Next step is coordinator integration and
independent review of the follow-up.
