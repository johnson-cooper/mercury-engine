# Native runtime validation

## Ethernet diagnostic (M-013)

The standalone PS2Build probe tests a wired PS2 adapter, DHCP and two UDP round trips.
It starts with an IOP reset. Boot it from local media such as USB. Use a PS2 with
integrated Ethernet or a compatible expansion-bay adapter on the same private LAN
as the host.

```powershell
node tests/emulator/netprobe.mjs --retail <host-private-IPv4> runtime/ps2/build/m013-retail
```

Use a new output directory each run. When the listener starts, copy
`build/bin/netprobe.elf` from that directory to USB. Verify its SHA-256 against
`SHA256SUMS.txt` and boot it within five minutes. Photograph the console screen with
`exchange PASS` and `summary PASS`, or its last step on failure. Record the console
and adapter models. The matched `netprobe-base.elf` reports the control memory sample.
The host reports whether it sent both replies. The console screen shows whether the
PS2 received them. Retail console results are pending.

## Initial runtime checks

**Physical hardware pending.** On 2026-12-13 the staged game rendered the
starter cube and badge under a private Windows PCSX2 instance. The VU1 path,
EE reference, near-plane fallback, sprite blending and invalid-data screens
were exercised. The timings below are individual emulator log samples.

## Reproduce

Use the [build guide](BUILD_SYSTEM.md) to cook Demo and make the in-tree
and staged GCC builds, including `ee-only.yaml`. From the repository root
use the same `$b`, `$app`, `$demo` and `$stage` variables. Follow
[instance isolation](EMULATOR_INSTANCES.md). Run
`node tools/emulator/pcsx2-instance.mjs setup` once for a new worktree only.
The test expects file logging, retail memory and a controller on port 1.

```powershell
cmake -S . -B $b -DP2E_BUILD_EDITOR=ON
cmake --build $b --config Release --target mercury_editor --parallel 8
& "$b/editor/Release/mercury-engine.exe" "$demo/project.p2proj" --screenshot "$demo/ref.png" --game
$cases = node tests/emulator/cases.mjs $app $demo runtime/ps2/build/bin/game.elf
Copy-Item -Force "$cases/still/GAME.PAK" "$stage/build/ee/bin/"

function Test-PrivateScene([string]$directory, [string]$mode) {
    node tools/emulator/pcsx2-instance.mjs launch --elf "$directory/game.elf"
    if ($LASTEXITCODE) { throw 'Launch failed' }
    try {
        node tests/emulator/heartbeat.mjs $mode
        if ($LASTEXITCODE) { throw 'Scene check failed' }
    } finally {
        node tools/emulator/pcsx2-instance.mjs stop
        if ($LASTEXITCODE) { throw 'Stop failed' }
    }
}
Test-PrivateScene "$stage/build/gcc/bin" '--vu'
Test-PrivateScene "$stage/build/ee/bin" '--ee'
Test-PrivateScene "$cases/still" '--vu'
Test-PrivateScene "$cases/alpha" '--alpha'
Test-PrivateScene "$cases/near" '--near'
Test-PrivateScene "$cases/missing" '--error'
Test-PrivateScene "$cases/corrupt" '--error'
node tools/emulator/pcsx2-instance.mjs status
```

The [fixture generator](../tests/emulator/cases.mjs) creates a fresh directory
per run. The [log test](../tests/emulator/heartbeat.mjs) checks the private
process, memory setting and matching ELF. Positive runs require two advancing
pad-ready heartbeats with rising update counts, stable heap and the requested
geometry counters. Error runs require a PAK diagnostic before readiness.
Timeout is 20 seconds. Screenshots and pixel checks are separate manual steps.

## Run record

- Native source `16b47e9`, common and editor base `95e289c`, PS2Build
  v2026.11.11, GCC 15.3.1, default EE optimization and debug symbols.
  [Sizes and limits](MEMORY_BUDGETS.md) include GS page padding.
- PCSX2 `d75a0ad`, D3D12, NTSC, `ExtraMemory = false`, private slot 2.
  The log showed the sibling `host:` path, entry 0x00120D18 on the in-tree
  build, SIO2MAN and PADMAN. The missing patches.zip overlay did not block
  execution. No shared input was injected.
- SHA-256 for the local files below. Debug paths can change ELF hashes.

| File | SHA-256 |
|---|---|
| In-tree game.elf | `0C5434B118E2DAF9425CC6B46E26A5489E73BBFFF2AFAD7149516D1AE3B9179A` |
| Staged GCC game.elf | `1B2730298577E0B5D36847BF935F94E4824393FF1819D85F92B31B94CE0B5FCC` |
| Demo GAME.PAK | `700A221E5D5E9A8C4FF68056A184A8CFB9693D6A6EAB91AFC0EB45DB37AA176D` |

Staged demo log and selected test output

```text
P2E ready pak=22752 arena=352/262144 heap_limit=524288
PASS starter scene at frames 60 and 120 P2E heartbeat frame=120 updates=119 dropped=0 pad=1 buttons=0000 arena=352 heap=4284 textures=24576 triangles=14 clipped=0 vu=1 sprites=1 frame_us=16684
PASS rejected PAK: invalid or corrupt data
PASS rejected PAK: Cannot open GAME.PAK
```

The moving run still reported heap 4,284 at frame 240. The EE-only paused
run showed 14 triangles, no VU batches and heap 1,724 at frame 120. Raising
the paused camera near distance from 0.1 to 4 cut the cube. The EE fallback
reported 17 triangles, seven clipped and zero VU batches. The corrupt fixture
has an invalid header. Both negative cases showed a white-on-black reason
and restart instructions instead of entering the update loop.

## 3D renderer (PCSX2 only, 2026-12-14)

`node tests/emulator/compare.mjs <p2cook> <editor> <first-person demo> <game.elf> <EE-only game.elf>`
compares the console picture with the desktop preview, and VU1 with the EE reference, from fixed
viewpoints. Results are in [BENCHMARK_RESULTS.md](../BENCHMARK_RESULTS.md).

PCSX2 does not time VU1, so these need a console: frame rate in the start view and the reactor
hall (`P2E render` lines), tearing or missing triangles from XGKICK or double buffering, cache
coherence of the DMA chain, precision at the guard band edges, and Z16 fighting far away.

## Image comparison

Local captures for this run are in `runtime/ps2/build/demo/`, ignored by
Git. `ref.png` comes from the editor. Win32 PrintWindow captured the verified
private process's client area for `game.png` (moving staged demo), `vu.png`
and `ee.png` (paused), `near.png`, `alpha.png`, `missing.png` and `corrupt.png`.
The editor preview leaves the cube at its initial pose. For a comparable
frame the still fixture sets spin to [0,0,0] without changing the rotation.
The moving screenshot shows a different phase as expected.

Using the clear color to locate each viewport gave (267,69) at 662×497 in
the desktop image and (316,21) at 1288×963 in PCSX2. Excluding toolbar and
edge bands, foreground was any channel over 40 levels from the clear color.
The left quarter isolates the badge. Bounds below are left, top, right and
bottom mapped to the 640×448 design grid.

| Feature | Desktop Game | PCSX2 VU1 |
|---|---|---|
| Cube | 219.46, 145.13, 433.11, 343.44 | 219.63, 145.15, 433.29, 344.26 |
| Badge | 49.31, 49.58, 110.21, 109.97 | 49.69, 49.78, 110.31, 110.72 |

All measured edges agreed within one design pixel. The cube's three visible
faces, checker pattern and upward badge detail agreed visually. A repeating
checker alone cannot disambiguate all UV reflections. Both images contained
exact RGB samples for clear (24,28,48), gold (235,190,80), blue (60,90,160),
green (40,200,150) and white (250,250,250). The PCSX2 capture was slightly
softer vertically. Sampling nearest each design pixel center gave mean
absolute RGB channel difference 1.215 of 255 across the viewport, with 6,391
pixels differing by more than 30 in any channel. Between the paused VU and
EE captures no pixel exceeded that threshold. These comparisons include
presentation filtering and rescaling.

The alpha fixture adds two overlapping 80×80 quads at y=150, with alpha
128/255. Cooking places blue (layer 1) below red (layer 2) despite the
opposite input order. At design x=480, 520 and 560 the observed RGB values
were (132,14,24), (126,7,72) and (12,14,144), exactly the expected red-only,
red-over-blue and blue-only samples. The log reported three sprites and 18
triangles. After the final test the instance script reported stopped with
both listener lists empty.

## 2D renderer run (PCSX2 only, 2026-12-14)

Everything here is an emulator observation. No console was used.

Source: branch `codex-ps2-runtime` on merge `a837efd`, PS2Build v2026.11.11,
GCC 15.3.1, private PCSX2 instance slot 2, `ExtraMemory = false`, software
renderer as shown in the emulator status bar. The audio backend was still the
silent placeholder. Every build finished without warnings.

### Emulator cases

Cook the platformer and starter templates into fresh directories, build the
in-tree and staged ELFs as above, then

```powershell
$cases = node tests/emulator/cases.mjs $app $demo runtime/ps2/build/bin/game.elf
$replay = node tests/emulator/platformer.mjs $app $platformer runtime/ps2/build/bin/game.elf
Test-PrivateScene "$cases/rotate" '--rotate'
foreach($m in 'roundtrip','restart','dense','transforms') { Test-PrivateScene "$replay/$m" "--$m" }
# The unmodified platformer directory with game.elf beside its PAK:
Test-PrivateScene $platformer '--platformer'
```

`platformer.mjs` needs `ps2build` on PATH. It builds a separate test ELF that
links [replay.c](../tests/emulator/replay.c) with `--wrap=p2e_world_update`, so
scripted pad input reaches the unchanged game without touching the host's
controller devices. The jump timings belong to the current template levels.

| Mode | Observed |
|---|---|
| `--platformer` | 66 sprites, 5 batches, 4 binds, 171 GIF QW |
| `--roundtrip` | Level 1 to level 2 and back in 571 updates each; 4 and 3 coins taken, then counters reset to 0/9 and 0/10; heap 4,604 after both loads |
| `--restart` | Same scene reloaded twice; 0/10 after each; arena 1,936 and heap 4,604 unchanged |
| `--dense` | 4,480 quads, 70 batches, 9,056 QW across several DMA packets |
| `--transforms` | Mirrored X and Y, rotated, mirrored and rotated, canvas-crossing and fractional positions; 57 sprites, 10 triangles, 3 clipped |
| `--rotate` | Quad, clipped rotated sprite, quad with VU1 cube; 2 batches, 2 binds |
| `--vu`, `--ee`, `--alpha`, `--near`, `--starter`, both `--error` | Passed on the merged source |

The heap figure is the SDK break, so it shows no growth across these two scene
loads, not the absence of every possible leak. The runtime allocates nothing per
scene.

### Desktop comparison

PCSX2 window captures were resampled to 640x448 and compared with
`mercury-engine <project> --screenshot out.png --game [--play]`.

| Scene | Mean absolute channel difference (of 255) | Pixels differing by more than 30 |
|---|---|---|
| Platformer level 1 | 1.17 | 4,335 |
| Level 2 | 1.31 | 3,856 |
| Starter, spin stopped | 0.68 | 1,764 |

Geometry, mirroring, rotation and clipping agreed visually. The differences sit
on sprite and tile edges (filtering and rescaling), on coins caught in another
animation frame, and on translucent texels: the PS2 cloud pixel was
(198,222,249), which matches source-over of (236,244,255) at alpha 190/255 on
the sky colour, while the editor capture showed (168,187,208). No sky-coloured
gaps appeared between tiles.

### Batched 2D path against the previous renderer

Baseline is `0b31d8f`, which is `37a93e6` plus timing counters only. Both ELFs
loaded the same PAKs. Values are medians of one sample per second over about
14 s. They are PCSX2 timings and say nothing about console speed.

| Scene | GIF QW before / after | Texture binds | `submit_us` before / after |
|---|---|---|---|
| Platformer level 1 | 1,228 / 171 | 5 / 4 | 1,078 / 118 |
| Level 2 | 1,426 / 193 | 5 / 4 | 1,246 / 128 |
| Dense, 4,480 quads | 80,959 / 9,056 | 70 / 1 | 69,977 / 4,659 |
| Transforms | 1,109 / 229 | 9 / 3 | 947 / 161 |
| Starter (3D cube and badge) | 48 / 35 | 2 / 2 | 57 / 43 |

The dense baseline missed VSync badly (about 12 presents per second, so only one
sample); the batched path held one present per field.

## Hardware test build (untested on hardware)

```powershell
node tools/hardware/package.mjs            # or: --p2cook <exe> --project <dir> --out <dir>
```

Set the `CMAKE` environment variable if the `cmake` on PATH cannot build native
programs. The script stages [staged.yaml](../runtime/ps2/staged.yaml), builds with
GCC, refuses a build with warnings, cooks the platformer and writes
`build/hardware/<build id>/`:

| File | Content |
|---|---|
| `copy-to-device/P2EDIAG/` | Standalone `diag.elf`, resident music platformer PAK. Keep `diag.map` on the host. |
| `copy-to-device/P2E/` | `game.elf` and `GAME.PAK`: **copy this folder** to the device |
| `copy-to-device/P2ESTREAM/` | The platformer with 40 s of streamed music and its level change |
| `disc/` | `P2E.iso` and `P2ESTREAM.iso` |
| `BUILD.txt` | Build identifier, source commit, tool versions, sizes, hashes, embedded modules |
| `CHECKLIST.md` | [The checks](../tools/hardware/CHECKLIST.md) to run and record |
| `PS2SDK-LICENSE.txt`, `MMCEMAN-LICENSE.txt`, `build*.log` | Notices for the embedded modules, build output |

USB: copy `P2E` to the root of a FAT32 or exFAT stick and start
`mass:/P2E/game.elf` from a homebrew launcher. Memory card: copy `P2E` to the
root of the card and start `mc0:/P2E/game.elf` (or `mc1:`). ps2link: serve the
two files and start `host:game.elf`. The launcher is not part of this repository.

### Diagnostic run

Follow [the checklist](../tools/hardware/CHECKLIST.md) from USB or host.
P2EDIAG.TXT is replaced automatically beside the ELF. The 3 KiB buffer
contains the same P2E diag lines as stdout. Failed prerequisites skip dependent
steps. Numeric reasons are 1 (dependency), 2 (no card consent), 3 (no resident
music), 4 (unsupported path). Code 0 also applies to human judgments, timeouts
and helpers returning a string or false. The timing check expects a mean field
within 1 ms of 16683 us NTSC or 20000 us PAL over 60 intervals. It measures the
debug console before the game renderer starts. The render step presents one
still game frame, then returns to the debug console. It cannot establish
sustained performance. Individual blocking SDK calls may still hang.
Physical testing is pending.

### Start-up by boot device

The runtime reads the device from `argv[0]` ([boot.c](../runtime/ps2/ee/boot.c)).

| `argv[0]` | IOP | Drivers loaded | `GAME.PAK` |
|---|---|---|---|
| `mass:`, `massN:` | reset | embedded `iomanX`, `bdm`, `bdmfs_fatfs`, `usbd`, `usbmass_bd` | beside the ELF, retried for 10 s |
| `mc0:`, `mc1:` | reset | `rom0:SIO2MAN`, `rom0:MCMAN` | beside the ELF, retried for 10 s |
| `mmce0:`, `mmce1:` | reset | embedded `iomanX`, `sio2man`, `mmceman`; later `padman`, `mcman`, `mcserv` | beside the ELF, retried for 10 s |
| `cdrom0:` | **kept** | none; CDVDFSV must answer within 5 s, the drive within 20 s | `cdrom0:\DIR\GAME.PAK;1` beside the ELF, retried for 10 s |
| `host:`, anything else | **kept** | none | the SDK's launch directory, one attempt |

`host:` is not reset because under ps2link its driver lives on the IOP. All paths
except MMCE then load `rom0:SIO2MAN` (once) and `rom0:PADMAN`, and audio loads its
two embedded modules when sounds are present. The optional save service loads
`rom0:MCMAN` once and `rom0:MCSERV`. An MMCE boot uses PS2SDK's embedded modules
in place of all four ROM ones. A save service
failure leaves gameplay available. A boot failure shows the reason, build
identifier, device, ELF path and PAK path. A reset has a 5 s limit. A single
blocked IOP call (module load or file open) has no time limit. A failed PAK read
reopens the file and tries again, three times in all, then stops with a reason.
The music stream gives up after 50 failed reads in a row until the scene asks for
other music.

Unsupported: HDD and MX4SIO. With `host:`, `cdrom0:` or an unknown device a
launcher that leaves its own `libsd` resident can still stop audio from starting.

### MMCE (SD2PSX, MemCard PRO2 and similar)

**Nothing of the MMCE file system has run anywhere.** PCSX2 emulates no MMCE
device (its source mentions MMCE only when converting card images), and no
console has been used.

`mmceman` is the PS2Build package `world/mmceman` (version 2.1, MIT), embedded
unmodified. Upstream [ps2-mmce/mmceman](https://github.com/ps2-mmce/mmceman) was
read at commit `7ce3d72b0488396a90b6048a74ccb49dc100d672`; no code was copied and
the commit the package was built from is not recorded by PS2Build.

- **Order:** IOP reset, `iomanX`, `sio2man`, `mmceman`, then `padman`, `mcman`
  and `mcserv`. `fileXio` is not loaded: the module imports only `iomanX`, and
  the runtime's plain `open` reaches `iomanX` devices as it does for `mass:`.
- **SIO2:** the port is shared with pads and cards. `mmceman` hooks `sio2man` to
  take turns, and upstream supports only PS2SDK's or SCE's 2.7 and later. In
  PCSX2, PS2SDK's `sio2man` alone under the ROM `PADMAN` and `MCMAN` worked, but
  adding `mmceman` left the pad silent and hung the first save. With PS2SDK's
  whole set everything passed. Whether the ROM set would work on a console is
  unknown.
- **Bus sharing:** one file read holds the SIO2 lock for its whole length (32 KiB
  in a scene load, 8 KiB for the stream), so pad polling waits for it.
- **Saves:** they always go to the card in slot 1, port 0. An MMCE device in slot
  1 is also a memory card, so saves go into the virtual card it presents at that
  moment, on its SD card. The game sends no game ID and never asks the device to
  switch cards. With the game in slot 2, saves still go to slot 1; an empty slot
  1 reports no card. As for a memory card boot, the stream pauses its reads
  during a save.

### Disc

`p2cook export <project> <file.iso> --elf game.elf` writes the image. The IOP is
not reset: the CDVD modules that the console or a disc loader set up are what
reads the disc. The runtime waits for the drive to report a disc and be ready,
selects CD or DVD mode from the type, and reads `GAME.PAK` through the ROM file
driver. Scene groups and streamed sounds start on 2,048-byte boundaries in the
PAK and are loaded in 32 KiB chunks; after a music loop the stream's 8 KiB reads
are no longer sector aligned, which the file driver buffers. Chunks of 32, 64 and
128 KiB gave the same load times in PCSX2 (12.1 s for nine groups of about
1.2 MiB, 0.9 to 2.4 s each). Its drive model is not a measurement of a console's.

### Boot and memory tests (PCSX2 only, 2026-12-14)

PCSX2 starts an ELF only from `host:`. [boot.mjs](../tests/emulator/boot.mjs)
therefore wraps `main` to pass the `argv[0]` a launcher would pass; the reset,
drivers, wait and file access are the shipping code, run against PCSX2's
emulated USB mass storage device (a generated MBR + FAT16 image) and folder
memory card. [memory.mjs](../tests/emulator/memory.mjs) exceeds each budget.

```powershell
$p = 'runtime/ps2/build/plat'   # a platformer project with its cooked GAME.PAK
node tests/emulator/boot.mjs $p build/Release/p2cook.exe
node tests/emulator/memory.mjs $p
```

| Case | Observed |
|---|---|
| USB, memory card | Platformer runs; `P2E ready` (audio modules loaded, samples uploaded) and `pad=1` after the reset |
| USB or card without `GAME.PAK` | `Cannot open GAME.PAK` |
| No USB device | `Cannot open GAME.PAK: USB device not ready after 10 s` |
| 124 KiB stack frame; 300 KiB allocation | `EE stack budget exceeded`; `EE heap budget exceeded` |
| `P2E_MEMSTATS=0` | Runs, no `P2E mem` lines |

### Disc and MMCE tests (PCSX2 only, 2026-12-14)

```powershell
node tests/emulator/disc.mjs $p2cook
node tests/emulator/mmce.mjs $p2cook
node tests/emulator/saves.mjs $p2cook mmce
```

| Case | Observed |
|---|---|
| ISO, streaming walk | 18 MB PAK, nine group loads, music looped, four saves, 0 underruns, 0 read errors |
| ISO, platformer | Disc type 0x12 (PS2 CD), frame 300 with a pad |
| ISO without `GAME.PAK` | `Cannot open GAME.PAK` |
| Two, then endless failing reads | Both reread; `GAME.PAK read failed after 3 attempts` |
| `mmce0:`, `mmce1:` | `no MMCE device answered in slot 1` (or 2) `after 10 s` |
| `mmceman` not loading | `Cannot load the MMCE driver` |
| MMCE module stack, files from `host:` | Pad, four saves, streaming walk with 0 underruns, and every `saves.mjs` card case |

The last row redirects `mmce0:` file opens to `host:`
([mmce_stack.c](../tests/emulator/mmce_stack.c)). It tests the modules sharing
SIO2, not an MMCE device. PCSX2 shows disc and module paths without the backslash
in its console log; the strings in EE memory have it. No test makes the stream
give up.

The emulator cannot establish: real module behaviour and timing on either
processor, spin-up and mount time of real sticks, exFAT and large sticks (only
FAT16 was generated), real memory cards, `mc1:`, ps2link, what a given launcher
leaves running or passes as `argv[0]`, and anything about audible output.

## Capturing performance

The EE build enables profiling by default. Set `defines: [P2E_PROFILE=0]`
on the EE target to remove collection, history, the save chord and the
overlay. `P2E_MEMSTATS=0` separately removes memory reporting. A capture
without memory reporting omits the memory line.

Press SELECT+START on port 1 to replace `P2EPERF.TXT` beside `GAME.PAK`.
The synchronous save can pause play. The result appears for 120 presents.
Only a fresh press writes again. The file retains up to 120 complete
60-frame windows per series in chronological order. See
[the inclusive series](BENCHMARKS.md#inclusive-presentation-telemetry)
for waits, storage stalls and lifetime totals. Media must be writable. A failed
write can leave a partial file.

Frame time runs from present to present, including logging. The first
present sets the baseline. In perf v1 save frames are excluded and the simulation
clock skips the write. Work includes VIF/VU and GS waits and excludes
only the vertical sync wait. Percentiles use nearest rank on 60 sorted
samples, so p99 equals the maximum. The scene is the last one in the
window. Batches include submitted mesh batches and 2D quad batches.
GIF quadwords follow the existing draw counter (PATH3 packets, DIRECT
payload and XGKICK vertex data, excluding XGKICK tags). If 16-bit VU
counters may have wrapped, the window omits tris, clipped and gif_qw.
When the audio service is present and idle the EE requests free IOP
memory asynchronously every 30 frames. A separate IOP probe supplies the
memory line even in silent scenes. No reply means no measurement.
Playback commands alone cannot establish the number of active voices.

The emulator test wraps the pad calls and times frames 61 through 360
outside the renderer, subtracting the measured sync wait. It uses the
same platformer PAK with profiling on and off. After the measurement it
holds and releases the chord twice, then compares the file with stdout.
Real storage latency, pad input and PAL pacing still need a console.

## Indexed texture comparison (PCSX2 only, 2026-12-14)

`node tests/emulator/indexed.mjs <p2cook> <game.elf> <EE-only game.elf>`
creates a starter project with 14 imported TGAs and duplicates it, changing
only the texture sidecars from `rgba32` to `auto`. It checks each format in
the cooked PAKs and the runtime's resident byte totals. The same textures
appear on cutout and blended meshes, sprites and rotated sprites. Both T4
and T8 cover widths 8, 16, 32, 64 and 256, including 8×8 and multi-page
images. T8 also exercises a 512×128 transfer.

On private slot 2, software rendering, the CT32 and indexed viewports
matched in all 1,244,208 captured RGB pixels on each of VU1 and EE-only.
CT32 used 917,504 GS bytes. Six T4 and eight T8 images used 245,760 bytes
plus 16,384 bytes for 38 palette blocks rounded to two pages. These are
window captures after presentation filtering. A physical console still
needs checks for palette loads, alpha transitions and narrow transfers.

## Scripted saves (PCSX2 only, 2026-12-14)

Run `node tests/emulator/saves.mjs build/Release/p2cook.exe` from the
repository root with the private emulator set up and stopped. The test stages
the [two-scene project](../tests/emulator/saves) and builds its scripts with
PS2Build. Other emulator builds use `runtime/scripts/default.c` if the
project has no C sources. The test changes only the private INI, selects
temporary cards and restores the original settings on exit. Folder cards
filter by ELF basename, so the test names its ELF after the hexadecimal
game ID to expose the same save directory on each boot.

| Cold boot | Observed in private slot 2 |
|---|---|
| Empty card | Load returned 2 (empty). The cave timer set variables 0 and 63 to 37 and -9. Save returned 1 (OK). |
| Restart | Load returned 1 and resumed scene 1 with 37 and -9. The timer saved 74 and -18. Both 288-byte files were present. |
| Collection disabled | Loaded 74 and -18 in scene 1. |
| One byte flipped in the newer file | Recovered 37 and -9 in scene 1. |
| Slot disabled or unformatted | Both load and save returned 4 (no device). Pad-ready gameplay reached frame 120. |
| Insufficient free clusters | Save returned 5 (full) without creating the save directory. |
| Truncated header and missing model | Next save rebuilt both browser files. A complete customized header and model had survived the earlier restart unchanged. |
| Directory in place of the second save file | Save returned 6 (I/O error). Both the older file and the blocking directory's contents survived. |

The first timer callback and save completion were 582 ms apart in one
emulator log. The first 60-sample profiler window ended on frame 62,
excluding the two I/O frames. It reported a 16,684 µs maximum and no late
frames. Frame 120 showed zero dropped updates. The test inspects the
Shift-JIS title, filenames and model data. Actual browser presentation
still needs a console.

## Mercury Engine failure checks

Use `node tests/emulator/recovery.mjs build/Release/p2cook.exe` with the
private instance stopped. Only the staged test links wrappers around file
reads, card writes, module loading and the game loop. It uses a temporary
folder card, saves screen captures and logs in the printed directory and
holds the two warning pictures after update 125 for window capture.

- A short card write leaves half the second save file. The game reports
  status 6, shows SAVE FAILED and can load the previous complete copy.
- If the audio modules cannot start, the game shows NO AUDIO for 180 frames
  and continues without sound. No playback or stream RPC is sent. Invalid
  sound data and sample upload failures are still terminal.
- A separate staged build fails the RPC thread start after both stream
  workers have started. The workers wait for the startup decision before
  touching their semaphores. On failure they exit themselves. The module
  remains resident so its code is valid until they exit. The EE gives up
  after at most 128 bind attempts and runs silently.
- A failed group read closes the file and tries twice more at the same
  offset. On the third failure, the error screen asks for a restart.
  The old scene cannot safely resume after its group has been overwritten.
- Invalid PAK magic stops before play with the reason and file paths.

The tests inject returned errors. They do not simulate a permanently hung
kernel or IOP call, physical card removal or power loss. The
[EE exception report](CRASH_DIAGNOSTICS.md) has a separate test ELF.

## Pending physical validation

Record date, operator, Fat or Slim SCPH model, region, display connection,
loader, storage path and device, source revision, ELF and PAK hashes, build
flags and tool versions, duration and observed failures. Keep console data
separate from emulator samples.

1. Cold boot and relaunch on both models with a loader that exposes the ELF
   path and its filesystem. Verify sibling PAK access, missing, oversized
   and truncated inputs, video centering, filtered output and PAL cadence.
2. Test port 1 analog mode, button transitions, start without a pad, removal
   and reconnect. Check resident module conflicts and blocked RPC calls.
3. Compare VU1 with EE at near and far intersections, large batch counts,
   high overdraw and GS capacity limits. Check cache coherence and ordering
   across GIF paths on console before overlapping submissions.
4. Check counter wrap, forced stalls and the four-step cap. Measure long-run
   frame distributions and memory peaks by domain before making performance
   claims. The short emulator samples include VSync and omit log overhead.
5. With a dedicated test card, save and reload after cold starts from USB,
   card and host. Check the browser title, crystal, copy and delete actions.
   Measure save stalls and check pad and audio recovery, card reinsertion,
   low free space and interrupted writes using expendable test data.

## The game as a network client (M-048)

After the probe above passes, try the PS2 client of the arena against the dedicated server:
[PlayStation 2 client](MULTIPLAYER.md#playstation-2-client). Note how long the link and the
address take, and pull the cable once in a match. The console is the first place this can be
checked.
