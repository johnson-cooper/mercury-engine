# M-052 A late frame by phase in the sectors check: report

Worker: Claude (claude-sonnet-5-5, effort high). Base: 0bbc68c. All PS2 results are from PCSX2
(this worktree's private instance). **Nothing has run on a console.**

## Status

Finished. The cause is measured, it is fixed by one constant, and `sectors.mjs` passes at all four
delays. The full suite passed 52 of 52 steps on the fixed code.

Commits on 0bbc68c: `3534e6e` (progress file), `650a398` (fix, test settings, TESTING.md), then
two documents-only commits (this report, the IOP trace patch).

## 1. The cause

The suspicion was right in what waited and wrong in what it waited for. A printed line did wait
behind a music-stream read on the IOP. It was not waiting for a file lock or for the stream's
lock: the stream's read kept the IOP's processor from the thread that serves the EE's writes.

Measured with `sectors_timing.c` (EE) and a temporary trace in `stream.c` (IOP,
`tests/emulator/sectors_iop_trace.patch`), the disc run, music start delayed 75 ms, base code. The
IOP's times are put on the EE's clock with `music_started_us=872069`, taken as the IOP's zero:

| What | EE time (us) | Took |
|---|---:|---:|
| IOP: the music's next 8 KiB read (a seek back from the sector, normally 863 us) | 23,036,990 | 35,539 |
| EE: first line after the last sector landed, `P2E render ...` (172 bytes), in `fioWrite` | 23,053,843 | 18,881 |
| EE: every later line of that frame | | 100 to 215 each |

The write returned 0.2 ms after the read did (23,072,724 against 23,072,529), and a write normally
takes 0.2 ms. The frame was `late_frame=1325`: its `draw` took 32 ms because the print is inside
`renderer_frame`. The same shape is in every late frame seen: `P2E mem` at 18,255 us in one
(delay 75, other build), `P2E render` 19,831 us in the first run (delay 100).

Why it depends on phase: a stream read normally takes 0.86 ms. The one that follows a sector load
has to seek back and takes 35.5 ms (IOP trace, every case). A line printed during those 35 ms
waits for the rest. The loads end at fixed times, the music's reads are every 0.65 s from its
start, so the delay decides whether the last load ends inside a read. PCSX2 repeats exactly for the
same image: runs of one build and delay are identical.

Why the print waits (the file server's priority). The EE's `printf` is an RPC to the ROM's file
server, a thread at IOP priority 96. The stream reader ran at 40. With the reader's priority as the
only change, and a seek forced before every read and a 2-byte line printed every 3 frames:

| Reader priority | Main-thread writes over 3 ms |
|---|---|
| 40, 46, 60, 90, 96 | 3 to 5 of 40, 18 to 66 ms each |
| 97, 112, 120 | none |

So the file server is at 96, and a disc read does not let a thread at its priority or below run
until it returns. That the read itself waits by polling is an inference from this and not seen in
the ROM's code.

Fix: the reader's priority 40 to 120 (`runtime/ps2/iop/stream.c`, `stream_init`). The voice thread
(22, refills the SPU2 ring) and the RPC threads (24) stay above it; eight slots are seconds of
music.

## 2. Results

| Check | Result |
|---|---|
| Base, disc run, no tracing, delay 0 / 50 / 100 / 200 | late at 0 and 100; passes at 50 and 200 (one load each, `late=1`) |
| Fixed, `sectors.mjs` at 0, 50, 100, 200 ms, 3 runs each (`runtime/ps2/build/m052-delays.txt`, removed with the folders; figures below) | 12 of 12 exit 0: path, disc and damaged pass, no late frame, underrun or read error; disc loads 735 ms at most (785 ms at 200) |
| Fixed, disc run only, more delays: 25, 75, 125, 150, 175, 300, 400 ms | 5 loads each, 0 late, 0 underruns, 0 read errors |
| Fixed, forced seek before each read, a line every 3 frames, priority 120 | no main-thread write over 3 ms (40: 26 to 64 ms) |
| MSVC Release (19.44), `cmake --build build --config Release` | no warnings |
| `ctest --test-dir build -C Release -j4` | 43 of 43 |
| `tests/emulator/suite.ps1 -OutDir runtime/ps2/build/suite-m052` on `650a398` | 52 of 52 and "PASS combined emulator suite"; `sectors`, `streaming` (host, USB, card, damaged), `disc`, `mmce`, `mixer`, `network` pass |

The three runs per delay were identical, as noted above, so they show four phases and repeatability
rather than twelve. PS2 builds: `sectors.mjs` and the suite's builds reject any compiler or linker
warning; none. Instance stopped. My other output folders are removed; `suite-m052` stays.

## 3. The delay is a test setting

`tests/emulator/sectors_timing.c`, put in place with `--wrap` by `sectors.mjs` only when
`P2E_MUSIC_DELAY_MS` (0 to 1000) or `P2E_STALL_TRACE=1` is set, and it then builds its own ELF
(giving `game.elf` with either is refused). `runtime/` carries nothing of it. The suite's
`sectors` step is unchanged (delay 0, the ELF the suite built).

## 4. A game outside a profiling build

Yes, it could see the same late frame on the base code. The prints are not only the profiler's:
`P2E render`, `P2E draw`, `P2E heartbeat` and `P2E audio` are in `renderer.c`/`main.c` under no
`P2E_PROFILE` condition. Evidence: a build with `P2E_PROFILE=0, P2E_MEMSTATS=0`, tracing on,
delay 100 ms, base code, disc: `late=1` on the last load, `P2E render` waiting 18,878 us. The same
build with the fix, delays 0 and 100: no late frame, no main-thread call over 3 ms.

What else calls the IOP in a frame, and what I know of it:

- The audio and probe calls are `SIF_RPC_M_NOWAIT` (never waited); pad reads copy memory.
- Blocking calls are file calls and prints (the case above, fixed), memory card calls (a save is
  excluded from frame timing already) and the network's lwIP/netman calls. Those servers' priorities
  were not measured. Anything on the IOP at priority 40 or numerically above (pad, card, network
  drivers) was held by a disc read before the fix and is not now. I measured only the file server.
- Not fixed, by design: a line printed while an EE sector read is in flight waits for that read,
  because the SDK's file lock is shared (`sectors.c`). The runtime holds its own lines for that. The
  one exception I found is `main.c`'s `P2E save/load slot=...` line, which is printed after a save
  request without checking `sectors_reading()`; a save already takes the frame out of timing. A game
  script that prints during a sector load would wait the same way; not measured.
- A game that streams from USB, a card or `host:` was not shown to have the fault: those reads are
  short in PCSX2 (`streaming.mjs` passes on all three). That is no statement about hardware.

## 5. Not done and unproven

- Console. The seek time (35.5 ms), the file server's priority (96, bracketed with this BIOS) and the
  reader's behaviour on a real drive and ROM are PCSX2's. Another ROM's file server may differ; 120 is
  below the server here; other ROMs and a console were not checked.
- The time the music reader may wait to run, with a busy higher-priority thread, was not stressed.
  No underrun in any run above; `streaming`, `mixer` and `disc` in the suite pass.
- IOP threads other than the file server were not measured.
- The hitches of 50 to 65 ms at frames 361 and 1021 seen with forced seeks and the old priority are
  the same fault outside a load (a render line printed during a read); they go with the fix.

## 6. Proposed text for the other records

**D-033 (new, DECISIONS).** The music reader runs below the ROM's file server (IOP priority 120,
server 96). A disc read holds the processor against its priority and below, and the server carries
out every EE file call and printed line, so a read that had to seek held a frame for the seek
(M-052). Not chosen: holding the EE's prints while the stream reads (the EE cannot see the stream's
reads, and it would hide the wait, not remove it); a logging thread (a second thread at the same
SIF server, D-029).

**R-075 (TEST_RESULTS).** As section 2: the base code late at delays 0 and 100; the fix at 0, 50,
100, 200 (3 runs each) and seven more; MSVC, CTest 43/43, suite 52/52 on `650a398`; not run:
console, other drives, USB/card as the stream's device at the failing phases, the IOP's other threads.

**PS2_HARDWARE.md, streaming paragraph.** "A reader thread" -> "A reader thread, at IOP priority 120,
below the ROM's file server (96), because a disc read does not yield the processor to it".
**Unverified on hardware** add: the file server's priority on other ROMs and the seek time.

**CHANGELOG.** Fixed: a game that streams music from a disc could drop a frame when a line was
printed or a file call made while the music's read was seeking, for example just after a world
sector loaded.

**KNOWN_ISSUES / BLOCKERS.** The late-frame entry for `sectors` (M-050, R-073) is resolved.

## How to check

```powershell
node tools/emulator/pcsx2-instance.mjs setup
foreach ($d in 0,50,100,200) {
  $env:P2E_MUSIC_DELAY_MS = $d
  node tests/emulator/sectors.mjs build/Release/p2cook.exe build/editor/Release/mercury-engine.exe
}
$env:P2E_MUSIC_DELAY_MS = 100; $env:P2E_STALL_TRACE = 1   # a late frame prints P2E trace lines in disc.log
```

To see the fault again, set the reader priority in `stream_init` back to 40 and run at 0 or 100.
