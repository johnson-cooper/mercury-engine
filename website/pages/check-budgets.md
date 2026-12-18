# Check your PS2 budgets

Open any playable template. For runtime timing you also need a PS2Build and PCSX2 setup.

## Steps

1. Open **PS2 Budget** and read the warnings. Click a warning to locate its cause.
2. Compare texture use, sound memory and main memory. These are separate pools.
3. If a texture can switch to a lossless indexed format, use **Use auto format** and check the new texture cost and appearance.
4. Use **Build and Run**, then read **Profiler** while you visit the most expensive area. Compare frame times with the configured frame target.

## Common mistakes

A successful budget check does not guarantee that your scenes run within their frame target. Test the busiest views and scene transitions.

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: ran the cooker budget command on every stock CLI template; interactive timing remains to be rerun, and captured the first frames of benchmark in the installed editor's Play mode. Interactive edits remain to be rerun. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Budget tools](budgets.html)
