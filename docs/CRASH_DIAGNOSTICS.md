# Mercury Engine EE crash diagnostics

Photograph the whole screen, record the console model and boot device and restart.
The EE halts. It never attempts a save or resumes a damaged game. The serial line
starts with `P2E CRASH`. PCSX2 records it in the private instance's `emulog.txt`.

Numbers are hexadecimal. `cause` is CP0 Cause, `epc` the exception PC, `bad`
BadVAddr (meaningful for address and TLB faults), and `sr` Status. The screen
also gives the exception mnemonic and the low 32 bits of RA, SP, FP, GP and
A0 through A3. `scene` is the current or incoming PAK entry. `asset` is the
last scene group (by scene entry), texture or resident sound loaded. FFFFFFFF
means unset. The stream reader runs independently on the IOP. Heap bytes are
the last sampled SDK break above the image, sampled at scene start and every
60 frames. Arena bytes are the current world's requirement. The screen folds
letters to upper case.

## Find the source line

Keep the exact unstripped `build/bin/game.elf`, `build/game.map`, sources,
compiler version and build ID together before replacing a build. Both PS2Build
templates request debug information and a map. Use a fresh build directory per
release. The hardware packager stages a revision and time in `ee/build_id.h`.
For local builds the fallback time is when crash.c compiled, so it can repeat
on incremental builds. Check the ELF hash as well.

In PowerShell substitute the recorded EPC and the matching ELF path.

```powershell
$ee = "$env:LOCALAPPDATA/ps2build/toolchain/ee/bin/mips64r5900el-ps2-elf"
& "$ee-addr2line.exe" -f -i -e build/bin/game.elf 0x00122438
```

If the high bit of Cause is set, the fault was in a branch delay slot.
Look up EPC + 4 too. For a normal linked call, RA - 8 is a clue to the caller.
Optimisation and inlining can make a line ambiguous. Check the disassembly
with `& "$ee-objdump.exe" -dS build/bin/game.elf`. A mismatched ELF can give a
plausible but wrong answer.

## Scope and evidence

Inspected PS2Build sdk-core v2026.11.11 locally, including `kernel.h`,
`sio.h`, `debug.h`, `crashscreen.h` and the matching libraries with EE
`nm` and `objdump -dr`. The SDK crashscreen package has its own vector and
stack, but its report hook follows calls to kputs and write. A blocked write
could prevent the hook from recording game state. The ordinary debug screen
uses kernel services and formatted output. Neither path is used inside our
exception handler.

The EE kernel dispatches exceptions 1 to 3 through SetVTLBRefillHandler and
4 to 7 and 9 to 13 through SetVCommonHandler. Mercury Engine takes over
those vectors at main, including BREAK. Do not combine with a debugger that
owns them. The handler uses a separate 4 KiB stack, fixed buffers, bounded
EE SIO polling and single quadword GIF FIFO writes to both existing buffers.
It assumes the normal retail memory mapping and the renderer's CT32 layout.
It avoids allocation, syscalls, stack walks, file I/O, DMA and IOP services.
Before video initialisation only serial output is attempted. A stuck GS,
busy DMA, damaged code or data, a second exception or a disconnected serial
port can prevent output. Interrupts, syscalls, hangs and IOP faults are outside
its scope.

Run `node tests/emulator/crash.mjs build/Release/p2cook.exe` with the private
instance stopped. Its staged ELF alone links the test wrapper. It triggers
BREAK during update, checks one serial record, checks seven rows of the
captured picture and resolves EPC to `crash_fault.c`. Only this exception has
been tested in PCSX2. Console validation, PAL and faults during DMA are pending.
