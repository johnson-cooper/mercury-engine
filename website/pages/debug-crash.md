# Read a crash report

Use a photo of the PS2 crash screen and the exact ELF and build outputs that produced it.

## Steps

1. Capture the whole screen and write down where the game stopped and what input led to it.
2. Copy the exception, program counter and return addresses from the report. Match them to the same build's symbols using the crash diagnostics guide.
3. For an editor crash, reopen the project and use **Help > Open the log folder**. Check `editor.previous.log` and recover the autosave if offered.
4. Recreate the smallest failing case. Record whether it happened in desktop Play, PCSX2 or on hardware along with the version.

## Common mistakes

Addresses from one ELF can resolve to different source locations in another ELF. Keep the build that crashed.

## Verification

**Verified with** Mercury Engine 0.4.0: 0.4.0 repository evidence records a PCSX2 crash-screen test; no fresh crash was injected. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Symbolization and saved reports](crashes.html)
