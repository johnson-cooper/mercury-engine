# Native runtime validation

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
cmake --build $b --config Release --target p2e_editor --parallel 8
& "$b/editor/Release/p2e_editor.exe" "$demo/project.p2proj" --screenshot "$demo/ref.png" --game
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
