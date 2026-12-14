# Native runtime validation

**Physical hardware pending.** The following evidence is from a private Windows
PCSX2 instance on 2026-12-13. It establishes a toolchain and presentation
baseline. It gives no retail performance or long-run stability result.

## Reproduce

Build [heartbeat.elf](BUILD_SYSTEM.md) with GCC first. Follow
[instance isolation](EMULATOR_INSTANCES.md). Run the first command once for a
new worktree only. A configured controller on port 1 and emulator file logging
are needed for the positive test.

```powershell
node tools/emulator/pcsx2-instance.mjs setup
node tools/emulator/pcsx2-instance.mjs launch --elf runtime/ps2/build/bin/heartbeat.elf
node tests/emulator/heartbeat.mjs
node tools/emulator/pcsx2-instance.mjs stop
```

Always stop this instance through the script after testing, including failures.
The test checks the running executable, retail memory setting, matching ELF
log and **new** increasing frame counts with successful pad reads. It times
out after 20 seconds of polling. It neither presses buttons nor tests pixels.

## Run record

- Source commit `3f453d8`, PS2Build v2026.11.11, GCC 15.3.1, EE default
  optimization, debug symbols. ELF SHA-256
  `57c50b0185db904fe1ae09adae245b3609cfa8786e2bf92bbe5f516084b80505`.
  Paths in debug info may change hashes in other worktrees.
- EE readelf reported ELF32 little-endian executable, flags `0x20920025`
  including 5900 and mips3, entry point `0x0011bab0`. See
  [image and allocation sizes](MEMORY_BUDGETS.md).
- PCSX2 `d75a0ad`, D3D12, `ExtraMemory = false`, private slot 2,
  DebugServer 21522 and PINE 28022. The launcher reported both listeners on
  PID 28136. DebugServer MCP status showed `Paused: false` at EE PC
  `0x0011c0e0`. PINE game info was unavailable in debug-only mode.
- The private `.emu/pcsx2/logs/emulog.txt` reported entry at `0x0011BAB0`,
  CRC `99D0AFB8`, NTSC, ROM SIO2MAN and PADMAN loaded. Relevant lines

```text
[    4.3760] PS2 heartbeat frame=0 pad=0 cross=0
[    5.3751] PS2 heartbeat frame=60 pad=1 cross=0
[    6.3756] PS2 heartbeat frame=120 pad=1 cross=0
[   70.4394] PS2 heartbeat frame=3960 pad=1 cross=0
[   71.4405] PS2 heartbeat frame=4020 pad=1 cross=0
```

- Test output was `PASS heartbeat with pad reads at frames 3960 and 4020`.
  The script stopped PID 28136. A subsequent test correctly rejected the
  stopped instance. The emulator warned about missing `patches.zip` and
  extended language settings. Neither prevented this run.
- A second launch of the same ELF passed at frames 60 and 120. After
  stopping PID 24268, `node tools/emulator/pcsx2-instance.mjs status`
  reported `running: false` and both listener lists empty.
- A separate Win32 PrintWindow sample of the verified private heartbeat
  client area (1920×1009) found RGB (46,202,205) in the center and
  (12,22,40) at 20%, 32%, 68% and 80% across the middle row. This checks
  the idle rectangle and background. No shared input was injected.
- Pending checks include physical Cross transitions, unplug/reconnect, PAL,
  LLVM execution, cache coherency on hardware, measured memory growth and
  recovery from stuck RPC or VSync. The probe checks packet size, DMA and
  FINISH waits, but SDK initialization and VSync can block. It has no
  on-screen error console or graceful shutdown path yet.

## Physical checklist

For each run record date, operator, Fat or Slim SCPH model, region, display
connection, loader, storage device and path, source revision, ELF and PAK
hashes, PS2Build components, compiler and flags, resolution, buffer formats,
duration and observed failures. Record unmeasured counters as unavailable.
Keep hardware evidence separate from emulator logs.

1. Use an existing lawful homebrew loader to start the standalone GCC ELF
   on a retail Fat and Slim. No BIOS, assets or companion modules need to
   be packaged with the probe. Repeat cold boot and relaunch. Check
   centering, stable teal rectangle and navy background, no stale frames
   or flicker in NTSC and PAL. Capture serial output where available.
2. Start with and without a pad, reconnect port 1, hold Cross for yellow
   and release for teal. Verify input failures do not freeze rendering.
   Check a loader with already resident modules separately.
3. When scene support lands, verify adjacent GAME.PAK discovery on each
   supported medium, missing/truncated data errors and removal while
   streaming. Compare cube orientation, depth, clipping, texture edges,
   sprite order and alpha against the desktop scene.
4. Exercise repeated transitions, near-capacity allocations, audio looping,
   underruns, module load failures and orderly shutdown once implemented.
   Run beyond 72 minutes to cover a 32-bit microsecond wrap. Record memory
   high-water marks by domain, frame-time distribution, worst stall, drop
   counts, visual/audio defects and last heartbeat on failure.
5. Change one optimization, compiler, timing or driver variable per trial.
   Keep a known-good build for comparison. Hardware acceptance remains
   pending until results are recorded on a console.
