# Read a crash report

If the PS2 game crashes, the engine stops the Emotion Engine, draws a report and prints a line starting `P2E CRASH`
on the serial output. It never saves or resumes a damaged game. This walkthrough shows how to read the report and
find the source line.

## 1. What you need

- A photo of the whole screen, or the PCSX2 private instance's `emulog.txt`.
- The exact unstripped `build/bin/game.elf`, `build/game.map`, sources, compiler version and build ID of the
  build that crashed. Keep them together before building again.

## 2. Capture it

1. Photograph the whole screen. Note the console model and boot device.
2. Write down where the game was and what input led there.
3. In an emulator run, read `emulog.txt` for the `P2E CRASH` line.
4. Restart. Do not try to continue.

## 3. Read the fields

Numbers are hexadecimal. The screen folds letters to upper case.

| Field | Meaning |
|---|---|
| exception mnemonic | What the CPU reported |
| `cause` | CP0 Cause. The high bit set means a branch delay slot |
| `epc` | Exception program counter: where it happened |
| `bad` | BadVAddr; meaningful for address and TLB faults |
| `sr` | Status |
| RA, SP, FP, GP, A0 to A3 | Low 32 bits of those registers |
| `scene` | Current or incoming PAK entry |
| `asset` | Last scene group, texture or resident sound loaded; FFFFFFFF is unset |
| heap, arena bytes | Last sampled break above the image; the world's requirement |

## 4. Find the source line

In PowerShell, with the recorded EPC and the matching ELF:

```powershell
$ee = "$env:LOCALAPPDATA/ps2build/toolchain/ee/bin/mips64r5900el-ps2-elf"
& "$ee-addr2line.exe" -f -i -e build/bin/game.elf 0x00122438
```

1. If the high bit of Cause is set, look up EPC + 4 too.
2. For a normal call, RA - 8 hints at the caller.
3. Inlining can make a line ambiguous; check `& "$ee-objdump.exe" -dS build/bin/game.elf`.
4. A mismatched ELF can give a plausible but wrong answer. Compare the ELF hash with the build that crashed.

## 5. Narrow it down

1. Use `scene` and `asset` to tell which scene and loaded resource were active.
2. Recreate the smallest failing case. Record whether it happened in desktop Play, PCSX2 or hardware, with the version.
3. Add a breakpoint with the private PCSX2 instance and the engine's debug server if you can reproduce there.

## 6. A crash in the editor

1. Reopen the project. The editor offers its autosave if it can.
2. Choose **Help > Open the log folder** and read `editor.previous.log`.
3. Report the log with the steps that led to it.

## 7. Check the handler itself

The handler uses its own 4 KiB stack and fixed buffers, with no allocation or file I/O. Run
`node tests/emulator/crash.mjs build/Release/p2cook.exe` with the private instance stopped. It triggers a BREAK
in update, checks one serial record and a picture, and resolves EPC to `crash_fault.c`.

## What the handler cannot report

Interrupts, syscalls, hangs and IOP faults are outside its scope. A stuck GS, busy DMA, damaged code or data,
a second exception or a disconnected serial port can prevent output. Only BREAK has been tested in PCSX2;
console validation, PAL and faults during DMA are pending.

## Common mistakes

| What you see | What to check |
|---|---|
| addr2line gives nonsense | A different ELF than the one that crashed. |
| No `P2E CRASH` line | The crash is outside the handler's scope, or it is a hang. |
| The picture is unreadable | Photograph straight on; the report is also on serial. |

## Verification

**Verified with** the crash diagnostics document and its PCSX2 test record. **No fresh crash was injected for this
page**, and none was run on hardware.

## Next

[Troubleshooting](troubleshooting.html) or [Crash reports](crashes.html).
