# M-016 independent review of M-006

Reviewed candidate `07b6304a05a75bdae0c2cda0f1b1d8932b897ad9` against base
`fe8093358f6ff68e1c39b8cefae72430027f6704` from the clean
`johnson-cooper/mercury-net-review` checkout at `5beeb94`. Line references to
implementation and tests are at the candidate SHA. The review commit contains
this report only.

## Findings

**Low, missing independent byte check for a nonzero acknowledgment.**
The ACK_ONLY fixture leaves bytes 16–19 zero and expects a zero `ack.newest`
([fixture bytes](../../../tests/unit/net/test_net.c#L28-L31),
[fixture values](../../../tests/unit/net/test_net.c#L52-L54)). The loopback
exchange also acknowledges only sequence zero
([exchange](../../../tests/unit/net/test_net.c#L310-L323)). The receive-window
test checks nonzero sequence arithmetic directly, and the mutation test checks
accepted bytes by re-encoding through the same codec
([fuzz oracle](../../../tests/unit/net/test_net.c#L356-L360)). Reversing the byte
order at both ACK field accesses could therefore pass the suite.

To reproduce locally, use a 28-byte ACK_ONLY packet with session 1, sequence
0, ACK_VALID set, newest `0x12345678` and history `0x80000001`. Assert that the
encoded bytes at 16–23 are `78 56 34 12 01 00 00 80`. Decode that byte fixture
independently and check the newest value and the ACK queries at ages 1 and 32.
The standalone probe passed on the candidate. Extend the golden ACK fixture
with a nonzero value and retain ACK-of-zero in the exchange.

**Low, missing rejection check for valid individual rates in an invalid
combination.** The candidate correctly checks `snapshot_hz <= simulation_hz`
([validator](../../../runtime/net/src/codec.c#L54-L56)). The directed rate
mutations use a zero simulation rate, zero snapshot rate or a rate above 60
([decode cases](../../../tests/unit/net/test_net.c#L123-L129),
[encode case](../../../tests/unit/net/test_net.c#L182-L184)). A shared validator
that bounded both rates independently at 1–60 could still pass those cases and
the fuzz round-trip check.

To reproduce locally, copy the golden WELCOME, set byte 49 to 29 and leave byte
50 at 30. Use `invalid_wire` to assert rejection with untouched output. For the
encoder, copy the WELCOME packet fixture, set `simulation_hz = 29` and use
`invalid_packet`. The standalone wire probe confirmed rejection in both
directions using the same rate pair. Add the pair to the directed cases.

## Other checks

- **Framing and errors.** Compared all five byte fixtures and offset/width
  accesses with [protocol lines 19–55](../../NETWORK_PROTOCOL.md#L19-L55).
  Sizes are HELLO 44, WELCOME 52, REJECT 40, ACK_ONLY 28 and READY 28. In
  [codec.c](../../../runtime/net/src/codec.c#L98-L131) the decoder checks the
  framed and kind-specific lengths before touching the body. It rejects
  unsupported identifiers, noncanonical flags and reserved bytes, session
  values that violate the kind's zero/nonzero rule and invalid body fields
  before publishing the packet.
  The encoder validates fields and capacity before its first write. Prefix
  and short-capacity tests cover every kind. A future socket adapter must
  detect transport truncation before calling the decoder.
- **Sequence and ACK.** [window.c](../../../runtime/net/src/window.c#L3-L37)
  follows modular 32-bit subtraction, preserves state for duplicate, stale and
  half-range ambiguous packets, and handles advances of 31, 32 and 33 without a
  shift by 32. The tests cover wrap through zero, all 32 history ages,
  ACK-of-zero and the half-range boundary. Matching ACKs to outstanding
  sequences and enforcing direction, endpoint and session belong to the later
  session layer.
- **Queue and portability.** The two independent single-threaded FIFOs use
  caller-owned fixed storage, each with eight opaque datagrams of 1–1200
  bytes. A full send leaves the FIFO intact and a short receive reports the
  required size while retaining the head. Tests cover both directions, maximum
  size, exact buffer capacity and three wraps. The codec uses byte operations
  and fixed-width integers with no wire struct casts, heap, socket calls or
  platform headers. Host sizes on both tested compilers were 48 bytes per
  packet, 12 per window, 9,618 per queue and 19,236 per loopback.
- **Offline exclusion.** [CMakeLists.txt](../../../CMakeLists.txt#L120-L127)
  compiles the three sources only into the standalone test.
  `p2e_runtime`, the cooker and the editor retain their existing link inputs.
  [Direct](../../../runtime/ps2/ps2.yaml#L5-L7),
  [staged](../../../runtime/ps2/staged.yaml#L6-L8) and
  [diagnostic](../../../runtime/ps2/diag.yaml#L5-L8) PS2Build manifests have no
  network source, include or library entry.
  [Export staging](../../../editor/app/build.cpp#L80-L103) and
  [editor packaging](../../../editor/package.cmake#L27-L30) select common, PS2
  and script sources. The scoped Git search found network references only in
  the host test wiring. This is a source and build-graph check.

## Verification

Extracted `runtime/net` and `tests/unit/net` directly from the candidate with
`git archive` into `build/m016-review/candidate`. The initial MSYS tar
invocation interpreted the Windows drive colon as remote syntax and failed
with a name-resolution error. Windows system tar extracted the archive locally.
The worktree build folder holds all binaries, scratch tests and logs. Ran the
commands below from the extracted tree with TEMP and TMP under that build folder.

```powershell
gcc -std=c99 -Wall -Wextra -Wpedantic -Wconversion -Werror -O2 -Iruntime/net/include runtime/net/src/codec.c runtime/net/src/window.c runtime/net/src/loopback.c tests/unit/net/test_net.c -o ../net-gcc.exe
& ../net-gcc.exe
gcc -std=c99 -Wall -Wextra -Wpedantic -Wconversion -Werror -O2 -Iruntime/net/include runtime/net/src/codec.c runtime/net/src/window.c ../wire-check.c -o ../wire-check.exe
& ../wire-check.exe
```

Ran the MSVC commands from `build/m016-review/msvc` after loading the VS 2022
x64 environment with `vcvars64.bat`.

```powershell
cl /nologo /std:c11 /W4 /WX /Zi /O2 /fsanitize=address /I../candidate/runtime/net/include ../candidate/runtime/net/src/codec.c ../candidate/runtime/net/src/window.c ../candidate/runtime/net/src/loopback.c ../candidate/tests/unit/net/test_net.c /Fe:net-msvc-asan.exe /link /INCREMENTAL:NO /DEBUG
.\net-msvc-asan.exe
```

- GCC 15.3.0 strict C99 and MSVC 19.44.35228 x64 with AddressSanitizer both
  passed. Both reported seed `0x6d657263` with 15,752 accepts and 84,248 rejects
  across 25,000 random buffers and 75,000 fixture mutations. ASan reported no
  errors. The supplemental wire checks passed. Logs are `net-gcc.log`,
  `net-msvc-asan.log` and `wire-check.log` in `build/m016-review`.
- `git diff --check fe80933..07b6304` passed. The startup orchestration check
  flagged this review branch and worktree as missing from the coordinator's
  WORKERS.md snapshot. Shared records remain coordinator-owned.
- Full host CTest, PS2Build binaries, emulator, console, and other desktop
  platforms were outside this focused review. The coordinator owns the
  candidate test updates and integration checks.
