# Check your PS2 budgets

A PS2 has 32 MiB of main memory, 4 MiB of graphics memory, 2 MiB of sound memory and 2 MiB of IO processor
memory. The **PS2 Budget** window and `p2cook budget` tell you whether your project fits and how close it is.

You can do everything here on the desktop. Runtime timing needs PS2Build and PCSX2.

## 1. Run the budget on a template

```text
p2cook new budget-demo "Budget Demo" firstperson
p2cook budget budget-demo/project.p2proj
```

Actual output on the first-person template from this page's run:

```text
GS textures      264 KiB + 0 KiB palettes of 1296 KiB (largest scene)
SPU2 samples      58 KiB of 1536 KiB
Loaded data     1160 KiB of 9216 KiB (resident and the largest scene)
GAME.PAK        1160 KiB, 0 KiB of it streamed
Scene arena       12 KiB of 512 KiB

First frame of each scene (calculated):
  scenes/main.p2scene   5388 tris in view,    42 quads,   27 texture switches, 0.0 screens of 2D
advice: 9 textures can be indexed without changing a pixel, saving about 144 KiB of GS memory.
```

Read it: GS textures are what the largest scene needs against the 1296 KiB left beside the frame buffers;
SPU2 samples against 1536 KiB; loaded data against 9 MiB; the arena is per-scene state against 512 KiB.
The exit code is 0. It is 1 on an error, 2 on bad arguments.

## 2. A bad scene name

`p2cook budget budget-demo/project.p2proj nonexistent.p2scene` prints
`error: Cannot open ...` and exits 1.

## 3. Open the window

1. Open the project in the editor and open **PS2 Budget** (restore it with **View** if closed).
2. **Warnings** lists what cannot fit, targets exceeded and savings available. **Show** selects the object or asset.
3. **Memory** shows EE memory by use. **GS** shows textures, palettes and frame buffers. **Audio** shows SPU2
   and free IOP memory. **Scenes** shows each scene's first frame. **Profiler** shows reported timings.
   **Targets** is the performance profile.

## 4. Save graphics memory

1. In **GS** sort by size; find the largest texture.
2. Right-click it in **Assets** and choose a smaller or indexed format, or press **Use auto format** when
   offered. Indexed textures lose nothing when the picture has few colours.
3. Re-run the budget. The 144 KiB advice above drops once you take it.

## 5. Targets

Choose a profile in **Targets**: 2D, balanced 3D (default), large-world 3D (30 FPS) or custom. Memory budgets
can only be lowered below the real capacity. Triangles, texture switches, blended meshes and 2D screens are
**project targets, not console limits**; no console has measured them. Adjust from your measurements.

## 6. Errors the cooker enforces

| Error | Limit |
|---|---|
| Textures | 1296 KiB beside the frame buffers |
| Sounds | 1536 KiB |
| `GAME.PAK` | 9 MiB |
| Scene state | 256 KiB |

## 7. Measure a running game

1. Configure PS2Build and PCSX2 with **Help > Set up tools...**.
2. Press **F5** (**Build and Run**). The editor follows the emulator's log, with the EE console enabled.
3. Visit the busiest area, then open **Profiler**. Frame and EE work time, percentiles and late frames show.
4. On a console, hold SELECT+START; the game writes `P2EPERF.TXT` beside `GAME.PAK`. Open it with
   **Profiler > Open report**. That console path has only been run in PCSX2.
5. VU1 and GS busy time are not measured; they show "not reported". Emulator timing is not console timing.

## 8. Estimates to treat with care

- 2D screens drawn counts rotated sprites in full.
- Scene figures are for the first frame; another room differs.
- EE memory outside the program is a fixed capacity, not a reading.

## Common mistakes

| What you see | What to check |
|---|---|
| Budget passes but the game stutters | Test the busiest views and transitions; budget is not timing. |
| "not reported" | The game did not send that counter. |
| Export refuses | An error above. |
| No profiler data | PCSX2 EE console logging is off. |

## Verification

**Verified with** the built `p2cook` at the integration commit: `budget` on the first-person, platformer, gameplay,
RPG and racing templates (exit 0, output above) and a missing-scene run (exit 1). Window tabs are from the
[budget tools guide](budgets.html). The profiler path was not rerun. Emulator results are not hardware results.

## Next

[Performance and profiling](profiling.html) or [Play it on a PS2](play-on-console.html).
