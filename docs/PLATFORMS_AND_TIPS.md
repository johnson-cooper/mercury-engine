# Desktop preview, PCSX2 and hardware

Three places run your game. Only the last one is the truth.

| | Editor **Play** | PCSX2 | PlayStation 2 |
|---|---|---|---|
| Code | The same portable C runtime and your scripts, built for your PC | The PS2 program | The PS2 program |
| Picture | PC GPU, emulating the console's blending | Emulated GS | GS |
| Speed | Meaningless | Indicative for the main processor's and drawing work's shape, **not** a measure: VU1 and GS time are not modelled, caches are not timed | Real |
| Memory limits | Checked by the cooker, not enforced | 32 MiB, as configured | 32 MiB |
| Storage | Your disk | `host:`, USB image, card image or ISO, all fast and reliable | USB 1.1, memory card, disc or MMCE, with real delays and failures |
| Sound | PC audio | Emulated SPU2 | SPU2 |
| Good for | Rules, layout, scripts | Crashes, boot, memory, console-specific drawing | Everything, and the only evidence of performance |

Known differences between preview and console: fog and vertex colours are interpolated in screen
space on the console; the 16-bit depth buffer can flicker on far surfaces that nearly touch;
television overscan hides the edges of the picture.

**Status of this engine:** everything marked verified was verified in PCSX2. Nothing has run on a
console.

## Reading the numbers

The **Profiler** tab shows the time the game reports for each frame. A frame lasts 16.7 ms at
60 Hz. In PCSX2, treat a figure as a way to compare two versions of your scene, not as what a
console will do. Figures marked calculated (memory, triangle counts) do not depend on the
emulator.

## For artists

- Plan each scene's textures together: they share about 1.27 MiB.
- Draw at the size you show. 640x448 is the whole screen; keep text and important things about
  32 pixels from the edges.
- Prefer 16 or 256 colours; design palettes on purpose rather than letting the importer quantise.
- Use vertex colours and baked light in 3D instead of extra textures.
- Make models low and give distant ones a simpler version.

## For level designers

- One scene is one loading unit. A change of scene stops the game while its data is read, so put
  the break where a pause is natural, and use **Fade**.
- Hide what is far: fog, **Hide past**, and levels of detail.
- Avoid many overlapping transparent layers over the whole screen.
- Keep moving objects near each other and few; 1,500 spinning cubes cost 5.8 ms a frame in
  PCSX2, most of it updating them.
- Check the PS2 Budget window before and after adding content.

## For programmers

- No allocation: everything has a fixed capacity and a failure path. Check for `P2E_NONE`.
- Keep per-frame work small; use events and timers.
- Saving stalls the game (about 0.6 s for the first write in PCSX2): save at doors, not mid-jump.
- Your PC's compiler and the PS2's differ. Treat warnings as errors and build for PS2 often.
- A script fault stops the console on a [crash screen](CRASH_DIAGNOSTICS.md): keep indices in range.
