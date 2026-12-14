# Budget tools

The **PS2 Budget** window answers three questions and keeps them apart: what the project costs
(calculated from the cooked data), what the built program occupies (read from the ELF), and what
the running game did (reported by the game).

| Tab | Shows | Where it comes from |
|---|---|---|
| Warnings | Things that cannot fit, targets exceeded, savings available; **Show** selects the object or asset | calculated |
| Memory | EE memory by use; heap, stack, arena and PAK high-water marks | ELF and fixed capacities; reported |
| GS | Frame and depth buffers, textures and palettes, each texture's size and format | calculated |
| Audio | SPU2 samples; free IOP memory | calculated; reported |
| Scenes | First frame of each scene: triangles, quads, texture switches, blended meshes, 2D screens, arena; meshes by size | calculated with the portable runtime |
| Profiler | Frame and EE work time per second, percentiles, late frames, counters | reported |
| Targets | The performance profile | saved in `project.p2proj` |

## Targets

Four profiles: 2D, balanced 3D (the default), large-world 3D (30 FPS) and custom. Memory budgets
can only be lowered below the real capacity. The other numbers (triangles, texture switches,
blended meshes, 2D screens) are **project targets, not limits of the console**; no console has
measured them yet. Adjust them from your own measurements.

## Errors and warnings

Errors are the real capacities, and the cooker refuses to export a project that has one:
textures over the 1,296 KiB of GS memory beside the frame buffers, sounds over 1,536 KiB of
SPU2 memory, `GAME.PAK` over 9 MiB, or a scene needing more than 256 KiB of state.

`p2cook budget <project.p2proj> [scene]` prints the same analysis and exits with 1 on an error.

## Measurements

The game prints one line a second (format in `INTERFACE_CONTRACTS.md`).

- **Build and Run** follows the emulator's log. PCSX2 must have the EE console in its log
  (this repository's private instance does; in your own PCSX2 enable EE console logging).
  Emulator timing is not console timing, and PCSX2 does not time VU1 or the GS.
- **On a console**, hold SELECT+START: the game writes `P2EPERF.TXT` beside `GAME.PAK`. Open it
  with **Profiler > Open report**. This path has only been run in PCSX2.

VU1 and GS busy time are not measured. A value the game does not report shows as "not reported".

## Calculations to treat as estimates

- 2D screens drawn counts rotated sprites in full, including parts outside the screen.
- Scene figures are for the first frame; walking into another room changes them.
- EE memory outside the program (kernel, heap reserve, stack) is a fixed capacity, not a reading.
