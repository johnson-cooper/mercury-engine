# PS2 performance and memory

Use this guide after a scene works in Play. For timings, set up PS2Build and PCSX2 and use
a retail-memory configuration. The emulator measurements in the linked benchmarks were
tested in the PCSX2 emulator only; not yet run on a console.

## 1. Find the pool that is running out

| Pool | What charges it |
|---|---|
| EE main memory | Program, heap and stacks, game state and runtime data. Retail capacity is 32 MiB. |
| GS graphics memory | Framebuffers, depth buffer, textures and palettes. Retail capacity is 4 MiB. The normal layout leaves 1296 KiB for textures and palettes. |
| SPU2 sound memory | Resident sound samples and the audio system. Budget tools allow up to 1536 KiB of resident sounds. |
| IOP memory | Drivers, services and streaming work. The Audio tab can show reported free IOP memory. |

## 2. Reduce one cost and compare

1. Use **PS2 Budget > GS** to identify costly textures. Use the automatic indexed choice when
   available without losing colours. Keep palettes and texture size in the calculation.
2. In **Scenes**, look for many visible triangles, texture switches and blended meshes.
   Use simpler distant meshes, sensible hide distances and static baked lighting where appropriate.
3. In **Audio**, reduce large resident effects and use streamed scene music for long tracks.
4. In **Profiler**, compare the same route and camera before and after the change. Inspect late
   frames and the slow end of the timing distribution as well as averages.

## Common mistakes

Desktop Play and emulator timings are separate measurements. Some scenes change cost sharply
as the camera moves. The budget panel's scene summary uses its first frame.

## Next

[Measured benchmark scenarios](benchmarks.html), [memory layout](memory.html) and [budget tools](budgets.html).
