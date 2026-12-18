# PS2 memory budgets

Use [separate retail limits](PS2_HARDWARE.md). Track reserved capacity, current
use, peak simultaneous use, alignment waste and failed allocations per domain.
An uninstrumented value is unknown. A budget is a design input.

## P0 game footprint (M-002)

PS2Build GCC, default staged scripts, profiling and memory statistics enabled.
Matched staging paths of the same length (m2base and m2post under
runtime/ps2/build). The ELF includes debug paths. PT_LOAD includes padding,
excludes the fixed heap and stack, and determines the EE growth gate.

| Bytes | df2b3c6 | 0e6b6c5 | Increase |
|---|---:|---:|---:|
| Debug game.elf on disk | 1,868,728 | 1,895,440 | 26,712 |
| EE BSS (size) | 10,382,244 | 10,394,340 | 12,096 |
| EE PT_LOAD MemSiz (readelf -l) | 10,939,556 | 10,957,028 | 17,472 |

Limit 49,152 bytes. The present history uses 7,200 bytes for 120 records
and 4,096 for histogram counts. The diagnostic ELF runs separately.

## IOP sampling with P2E_MEMSTATS

After game services start, p2probe takes one startup sample and requests another
every 30 frames with one outstanding asynchronous SIF RPC at most. Each
`P2E mem` uses the last valid reply. `iop_sample_frame` is its request frame,
`iop_free_bytes` and `iop_largest_bytes` are sysmem totals and largest block,
and `iop_min_free_bytes` is the minimum total sampled since startup. The queries
run consecutively. Inconsistent snapshots are discarded. Missing fields mean
unavailable, and a frozen frame number indicates stale data. The probe doesn't
need libsd or p2audio. Perf v1 keeps its original optional audio counters.
P2E_MEMSTATS=0 removes the EE references and skips probe startup.

The GCC IRX has a 624-byte LOAD and a 2048-byte thread stack, plus kernel and
module overhead. On the silent starter in private PCSX2, host boot, the frame
90 sample showed 1,554,944 bytes free and 1,553,408 largest. This includes the
probe itself and cannot rule out transient pressure between samples.

## Runtime evidence

[Game build and run](HARDWARE_VALIDATION.md) on 2026-12-13. Image sizes
are for the in-tree GCC build. Runtime samples are from the staged demo.

| Quantity | Bytes | Basis |
|---|---:|---|
| ELF on disk with debug info | 1,066,552 | File length, staged build 1,066,980 |
| PT_LOAD at 0x00100000 | 0x991f44 in memory | EE readelf including padding |
| Text / data / BSS | 189,096 / 6,124 / 9,839,428 | EE size |
| PAK / world arena | 9,437,184 / 262,144 | Fixed BSS, used 22,752 / 352 |
| GIF / VIF1 chain / pad DMA | 65,536 / 131,072 / 256 | Aligned BSS arrays |
| TEX0 table | 8,192 | Per asset, included in BSS |
| SDK heap limit / sampled break | 524,288 / 4,284 | Link flag, EndOfHeap and _sbrk(0) relative to _end |
| GS color / depth | 2,293,760 / 573,440 | 280 CT32 pages + 70 Z16S pages |
| GS textures | 24,576 | 64×64 and 32×32 maps, 20,480 raw bytes |

Do not add ELF file, segment and section sizes together. The fixed buffers
are already inside the load segment. The installed startup linkfile defaults
to a 128 KiB stack. Heap break includes allocator slack and does not give
live bytes or a high-water mark. Project code uses no dynamic allocation
per frame. Stack peaks, SDK/RPC peaks, free EE and IOP RAM and SPU2 use
remain unmeasured.

## 3D renderer

Sizes from the sources; PCSX2 runs of Relay Station on 2026-12-14.

| Quantity | Capacity | Use and failure |
|---|---:|---|
| VIF1 chain | 2 × 4,096 quadwords | VU1: 2,440 quadwords at the start view, one send. EE only: 19,934, five sends. A full segment is sent early; an item larger than a segment or a DMA timeout stops with an error |
| Vertex data | none | DMA reads the PAK through REF tags |
| Mesh batch lists | 4,096 quadwords (64 KiB) plus 4 KiB of offsets, static | Built on first use, at most 7 quadwords a batch; a mesh that does not fit is emitted into the chain each frame |
| EE staging (EE only) | 2,464 bytes | One output packet of 51 vertices |
| EE clip scratch (EE only) | 960 bytes on the stack | Two polygons of ten vertices |
| VU1 data | 1,024 quadwords | Fixed layout, see the rendering document |
| VU1 micro | about 580 of 2,048 pairs | Checked at load |
| GS textures, demo | 270,336 bytes of 1,327,104 | Whole pages per texture |

## Profiler and palette storage

The EE stores the last 120 performance lines in 69,120 bytes and three
header lines in 960 bytes of BSS. The 60 sorted work samples take another
240 bytes plus fixed accumulators. `P2E_PROFILE=0` removes these buffers.
The T8 uploader reorders one 1,024-byte CLUT at a time on the stack and
uses the existing GIF packet for transfers.

## Scene groups and music streaming

The PAK buffer stays at 9,437,184 bytes. It holds the resident part (rounded up
to 64 bytes) and one scene group; `pak=` in the memory line is that sum. A file
may be 256 MiB. GS texture memory holds one scene's textures.

| Buffer | Bytes | Use and failure |
|---|---:|---|
| IOP stream slots | 8 x 8,192 | Read ahead of the voice; empty means an underrun |
| IOP silence half | 8,192 | Played on an underrun |
| IOP thread stacks | 2,048 + 8,192 | Voice and reader; the RPC thread keeps its 4,096 |
| SPU2 stream ring | 16,384 | Above the sample area, which shrinks to 0x10000..0x1B8000 |
| EE stream bookkeeping | about 9 KiB | Offsets per asset entry, request and reply packets |

On 2026-12-14 in private PCSX2 with `host:` boot the IOP module reported
1,433,600 bytes free, against 1,522,944 for the previous runtime, so the module
and its buffers took about 87 KiB. A USB boot reported 1,089,792 free. The EE
image grew by about 20 KiB. These are emulator samples, not console results.

## Disc and MMCE boot

Measured 2026-12-14 against the build before them, same staged configuration and
GCC. The loaded image and IOP figures are PCSX2 samples.

| Quantity | Before | After |
|---|---:|---:|
| ELF file with debug info | 1,693,736 | 1,849,116 |
| ELF file stripped | 408,000 | 552,640 |
| EE text / data / BSS | 280,944 / 126,060 / 10,377,220 | 285,496 / 266,044 / 10,377,316 |
| IOP free, `host:` or disc boot | 1,433,600 | 1,433,600 |
| IOP free, MMCE module stack | none | 1,392,128 |

The data growth is the five modules embedded for MMCE. They are resident on the
IOP only after an MMCE boot.

## Runtime memory line

[memory.c](../runtime/ps2/ee/memory.c) prints one line at start-up and with each
heartbeat (every 60 frames). `P2E_MEMSTATS=0` compiles it out.

```text
P2E mem image=10189892 text=202880 data=137216 bss=9849796 heap=5052 heap_high=5052/524288 stack_used=3024/131072 arena=1936/262144 pak=256176/9437184 scan_us=435
```

| Field | Meaning | Bound and failure |
|---|---|---|
| `image`, `text`, `data`, `bss` | Linker symbols: the loaded program, static buffers included | fixed at link time |
| `heap`, `heap_high` | `_sbrk(0) - _end`, now and highest sampled / SDK limit | **fatal above 256 KiB** |
| `stack_used` | Main thread stack, deepest painted word overwritten / size. `0/0` means unknown | **fatal with under 8 KiB free** |
| `arena`, `pak` | Largest scene and PAK / fixed buffers | refused at load, before this line |
| `scan_us` | Cost of the sample itself | |

Samples come from the platformer in PCSX2 on 2026-12-14: stack 3,024 to 3,824
bytes, heap 5,052 to 5,308 bytes, scan about 435 µs once a second (the emulator's
timing, not a console's). The budgets are checked once a second, so they give
warning, not protection: an overflow that reaches past the stack between two
samples is not caught, and an allocation that fails outright leaves the break
unchanged. Stack use of other threads and interrupt handlers, IOP RAM and SPU2
use are not measured. The image grew by about 250 KiB of embedded IOP modules and
boot code; the fixed 9 MiB PAK buffer remains most of it.

## EE envelope for the first scene

The specification's initial split sums to 32 MiB. Keep it adjustable. These
**planning ceilings** are in MiB. Charge the fixed PAK to the geometry
and texture row and renderer staging and tables to the renderer row.

| Region | Ceiling | Accounting |
|---|---:|---|
| System and image | 5 | First MiB, image excluding separately counted pools, stacks, SDK and startup allowance |
| Scene | 3 | World arena, transforms, mutable components and handles |
| Geometry and texture data | 9 | Complete PAK including table, headers, alignment and scene source |
| Audio and I/O | 2 | EE rings, pending SIF and filesystem buffers |
| Renderer | 2 | Command buffers, clipping scratch, upload staging, bounds and residency records |
| Physics and scripting | 2 | Unassigned until implemented |
| Temporary | 2 | Decoder, alignment and scene transition overlap |
| Reserve | 7 | Protected headroom |
| Total | 32 | All regions share one physical limit |

This groups the proposed 5 MiB geometry and 4 MiB texture allowances. Count
any statically reserved pool once, either inside image BSS or reclassified
to its row. Reject a PAK larger than its region after other reservations,
before reading. Check available space by subtraction before multiplying or
aligning. Keep the validated bytes immutable and alive through the final
referencing DMA. Unload in dependency order after fences. Bound any transition
overlap separately. A failed load must leave a diagnosable state.

From [format.h](../runtime/common/include/p2e/format.h) and
[world.c](../runtime/common/src/world.c), a full 2,048-entity world requires
`align16(48n) + align16(64n) + align16(n) = 231,424` bytes outside the PAK.
A 1,024-entry table costs 24,576 bytes inside it. One maximum 65,535-vertex
mesh costs 3,145,680 stream bytes plus its header. Independent maxima do
not imply simultaneous fit. Loading a PAK and then duplicating all vertices
would defeat the direct DMA layout.

## GS allocation model

Use **bytes** internally. PS2SDK graph addresses are 32-bit words, while
gsKit uses byte offsets. Convert only at the boundary. One page is 8,192
bytes, one block 256 bytes. FRAME and ZBUF use pages, TEX0 base and CLUT
base use blocks. Reserve surface stride and round each axis to complete
pages for a conservative estimate. For a tighter texture allocator model
the touched block addresses and actual transfer stride rather than just
rounding the total payload. See [gsKit texture sizing](https://github.com/ps2dev/gsKit/blob/19e43bcfb40a1ab76feab170385334122e0fe648/ee/gs/src/gsTexture.c)
and [graph VRAM units](https://github.com/ps2build/sdk-core/blob/053450c3f2dc5c8e6e67075801950fe5a922c2f6/core/graph/include/graph_vram.h).

| Format | Pixels per page | Pixels per block |
|---|---:|---:|
| CT32, CT24 | 64×32 | 8×8 |
| CT16, CT16S | 64×64 | 16×8 |
| T8 | 128×64 | 16×16 |
| T4 | 128×128 | 32×16 |

CT24 consumes a 32-bit slot. Depth at matching storage precision has the
same page dimensions but different block order. For 640×448, a CT32
surface costs 140 pages and Z16S costs 70.

| Calculated 640×448 layout | Pages used | Remaining KiB |
|---|---:|---:|
| Double CT32 without depth | 280 | 1,856 |
| Double CT32 + Z32 or Z24 | 420 | 736 |
| Runtime, double CT32 + Z16S | 350 | 1,296 |
| Alternative, double CT16 + Z16 | 210 | 2,416 |

The renderer checks every texture in the PAK before uploading. The 162
remaining pages cover `tex_bytes` (image pages) plus `clut_bytes` (all
palette blocks rounded together to whole pages). Round each image up
in both dimensions using the page shapes in `p2e/format.h`.

| Format | Page in texels | 512×512 image | CT32 palette blocks |
|---|---|---:|---:|
| CT32 | 64×32 | 1,024 KiB | 0 |
| T8 | 128×64 | 256 KiB | 4 |
| T4 | 128×128 | 128 KiB | 1 |

One T4 palette occupies a single 256-byte block even though its 16 entries
contain only 64 bytes. One through 32 blocks cost one 8 KiB page.

## Native gameplay and card storage

One persistent `P2eGame` holds the 64 variables, pending action, slot, status
and cooldown. Per-scene script and animation storage comes from the existing
512 KiB arena. The card driver reserves one aligned 2,112-byte transfer buffer (576 before the
save cap rose to 2,048 bytes, M-035; 288 before save schema 2, M-011; the save fixture gained 736 bytes of EE text and 320 of BSS),
one 64-byte directory record and one 964-byte browser header. The 648-byte
crystal model is constant data. SDK RPC buffers and alignment are additional.
A save is at most 1,868 bytes, so it takes one or two 1 KiB clusters; the browser files take one
each. For a new directory, the driver checks for at least six free clusters for the first save,
both browser files and directory records. With exactly six and a save over 1 KiB, the write
itself reports the card full. The root directory may need to grow as well.

On 2026-12-14 in private PCSX2, the scripted Crystal Run 2 fixture reported
a 10,422,980-byte EE image, 4,912-byte PAK and 256-byte arena use. The heap
break held at 5,436 / 524,288 bytes through the first save and frame 120.
Stack paint showed 4,896 / 131,072 bytes used after saving. These samples
include the SDK and profiling. They do not measure peak IOP usage.

## Stability sample in PCSX2

On 2026-12-14 the [soak test](TESTING.md) ran for 411.337 wall seconds,
including 300.967 seconds between the idle and done markers. The private
NTSC instance ran with software GS and retail memory. It loaded 301 groups
from `host:` including startup, restarted 60 times and saved 15 times.
The last heartbeat was frame 23,760. These are emulator measurements only.

| Sample | Result |
|---|---|
| EE heap break and sampled high-water | Both held at 5,148 bytes of 524,288 |
| Arena per scene | Entry 0 used 1,104 bytes and the other four each used 448, constant on re-entry |
| IOP free memory | 1,433,344 bytes at every audio sample |
| EE semaphores | 26 live at every cycle check, 7,358 created and 7,332 deleted at the last check |
| IOP streaming files | 121 opened, 120 closed, one still playing |
| Stream | 9,371,648 bytes played, 21 loops, zero underruns and read errors |
| Frame loop | 396 windows, zero late frames and zero dropped updates |

This uses deliberately small groups (10 to 24 KiB, at most 1,522 microseconds
to load here). It does not measure large level transitions or physical storage.
Saves still stall play and are excluded from frame timing.

These absolute numbers describe the test ELF at the time of the long run.
After the audio startup failure fix, a 36.478-second repeat with 48
transitions and 18 idle seconds also held steady at 3,868 heap bytes,
1,433,088 IOP bytes free and 26 live EE semaphores. The heap measurement
includes allocator slack and changes with image alignment.

## PS2 feature builds (M-005)

Measured on 2026-12-14 by `tests/emulator/features.mjs` with PS2Build GCC and
the staged recipe (`debug: true`, so the ELF file includes symbols). All values
are bytes. **BSS** and **Loaded** come from the EE ELF, **IRX** is the IOP
modules embedded in it, and **IOP free** is sampled at frame 90 after a `host:`
boot in PCSX2 with retail memory sizes. Other boot paths load other modules.
None of this was measured on a console.

| Features built | ELF | BSS | Loaded | IRX | IOP free |
|---|---:|---:|---:|---:|---:|
| All (also the unchanged template) | 1,894,980 | 10,394,340 | 10,956,644 | 261,573 | 1,430,272 |
| No 2D | 1,894,980 | 10,394,340 | 10,956,644 | 261,573 | 1,430,272 |
| No 3D | 1,832,176 | 10,188,772 | 10,736,228 | 261,573 | 1,430,272 |
| No audio | 1,847,540 | 10,376,804 | 10,911,972 | 239,031 | 1,554,944 |
| No streamed music | 1,885,028 | 10,385,572 | 10,941,476 | 256,821 | 1,520,128 |
| No saves | 1,787,048 | 10,384,292 | 10,857,636 | 181,275 | 1,577,216 |
| No MMCE | 1,753,600 | 10,394,340 | 10,816,356 | 121,736 | 1,430,272 |
| 2D only | 1,615,680 | 10,161,188 | 10,532,388 | 99,194 | 1,701,888 |
| 3D only | 1,678,752 | 10,366,756 | 10,753,060 | 99,194 | 1,701,888 |

"2D only" and "3D only" also leave out audio, saves and MMCE. Turning 2D off
removes nothing yet: scene fades and overlays use the same quad path. The
largest EE saving from one feature is 3D, at 205,568 bytes of BSS.

## Skeletal animation (M-037)

Only builds with the `skinning` feature reserve or link anything for it.

| What | Bytes | Where |
|---|---:|---|
| Skinned vertex streams | 395,264 | Static BSS: 12,352 vertices of position and normal. The frame's characters are skinned into it one after another; the VU1 path has finished with it before the next frame writes |
| Code | 6,560 | Text the feature adds to the default ELF (the other 400 bytes of M-037 are loader and draw changes) |
| State | 32 per skinned entity, 1 per mesh instance, rounded to 16 | Scene's world arena |
| One skin's data | 64 + 64 per joint + 4 per vertex + 16 per clip + 20 per joint per sampled frame | PAK, within the 9 MiB |

The largest skin the limits allow (32 joints, 1200 frames, 12,288 vertices) is about 820 KB. The
generated test character (32 joints, 138 frames in three clips) is 94,512 bytes at 1,008 vertices
and 139,632 at 12,288. Frames dominate: 40 s of 32 joints is 768,000 bytes.

The default game ELF (`runtime/ps2/staged.yaml`, PS2Build GCC, `debug: true`), measured
2026-12-16 from M-037's base commit and its tree:

| Build | ELF file | text | data | bss |
|---|---:|---:|---:|---:|
| Before M-037 | 2,148,456 | 319,500 | 268,316 | 10,396,324 |
| `skinning` off | 2,152,472 | 319,900 | 268,316 | 10,396,324 |
| `skinning` on | 2,203,192 | 326,460 | 268,316 | 10,791,652 |

With the feature off no skinning symbol is linked.

## Audio mixing (M-038)

No heap: the mixer and its buffers are static, and the request queue is part of the world.

| What | Bytes | Where |
|---|---:|---|
| Mixer: 17 voices and two volumes | 352 | EE BSS |
| Play command, pending and being sent | 224 each (were 144) | EE BSS |
| Audio status reply, with every voice's volume registers | 128 (was 64) | EE BSS |
| Request queue: 8 sounds, counted steps and volume changes | 104 (was 36) | `P2eWorld` |
| `p2audio.irx` | 6,889 (was 6,745) | IOP module file |
| Mixer and sound calls, all of `mixer.o` | 3,676 text | EE. A call no script makes is left out of the ELF |

The default game ELF (`runtime/ps2/staged.yaml`, PS2Build GCC, `debug: true`), measured
2026-12-16 at M-038's base commit (`d158d9e`) and its tree. **Stripped** is the same file
without symbols and debug data:

| Build | ELF file | stripped | text | data | bss |
|---|---:|---:|---:|---:|---:|
| Before | 2,201,864 | 595,952 | 326,460 | 268,316 | 10,791,652 |
| After | 2,233,184 | 598,256 | 328,668 | 268,460 | 10,792,228 |
| `audio` off, before | 2,153,068 | 568,612 | 321,908 | 245,724 | 10,774,116 |
| `audio` off, after | 2,179,604 | 568,996 | 322,372 | 245,724 | 10,774,116 |

With `audio` off the script calls still link and queue requests that nothing plays.

## Loops and music fades (M-041)

No heap. A world holds its 8 loops; nothing grows with their number.

| What | Bytes | Where |
|---|---:|---|
| Mixer: 17 voices, two volumes and the fade | 508 (was 352) | EE BSS |
| Play command, pending and being sent | 224 each (unchanged) | EE BSS |
| Audio status reply, with volume, pitch and envelope registers | 192 (was 128) | EE BSS |
| 8 loops of 32 bytes, handle counter and fade-out count | 264 | `P2eWorld` |
| `p2audio.irx` | 7,065 (was 6,889) | IOP module file |
| Mixer, loops, fades and sound calls, all of `mixer.o` | 8,016 text (was 3,676) | EE. A call no script makes is left out of the ELF |

A looping sound stays in SPU2 memory, at most 256 KiB each, inside the 1.5 MiB for samples.

The default game ELF, built as above on 2026-12-16 at M-041's base commit (`5286a22`) and its
tree:

| Build | ELF file | stripped | text | data | bss |
|---|---:|---:|---:|---:|---:|
| Before | 2,232,548 | 598,256 | 328,668 | 268,460 | 10,792,228 |
| After | 2,262,060 | 602,608 | 332,820 | 268,636 | 10,792,484 |
| Change | +29,512 | +4,352 | +4,152 | +176 | +256 |

With `audio` off (the `silent` profile of `tests/emulator/features.mjs`) the build still links:
ELF 2,206,108, stripped 569,892, text 323,180, data 245,724, bss 10,774,116. Against M-038's
`audio` off row that is +896 bytes stripped and +808 of text with data and bss unchanged; the ELF
file sizes come from build folders with different paths, which their debug data includes.

## Animation events, sockets and root motion (M-040)

No heap, and nothing unless the build has `skinning`.

| What | Bytes | Where |
|---|---:|---|
| Skin state | 40 per skinned entity (was 32) | Scene's world arena |
| Attached entity | 96 each, at most 16 | Scene's world arena |
| Skin record | 28 per skinned entity (was 20), 12 per event, 8 per attached entity | PAK, scene data |
| Scene header | 272 (was 256) | PAK, every scene |

The default game ELF, built as for M-041 above on 2026-12-16 at M-040's base commit (`f7e9334`)
and its tree:

| Build | ELF file | stripped | text | data | bss |
|---|---:|---:|---:|---:|---:|
| Before | 2,264,284 | 602,608 | 332,820 | 268,636 | 10,792,484 |
| After | 2,290,020 | 607,856 | 338,092 | 268,636 | 10,792,484 |
| `skinning` off, before | 2,213,100 | 595,952 | 326,260 | 268,636 | 10,397,156 |
| `skinning` off, after | 2,216,932 | 596,336 | 326,716 | 268,636 | 10,397,156 |

With the feature off no skinning or socket symbol is linked and nothing is reserved; the 456 bytes
of text are in the loader, which still checks the sizes and counts of the two new PAK sections.

## World sectors (M-044)

Sizes of the runtime template (`staged.yaml`, PS2Build, gcc), 2026-12-16. `game.elf` includes
debug information; the sections are what is loaded.

| Build | `game.elf` | .text | .data | .rodata | .bss |
|---|---|---|---|---|---|
| Before M-044 | 2,290,128 | 312,520 | 268,612 | 21,152 | 10,792,484 |
| `sectors` on (default) | 2,392,140 | 327,080 | 269,092 | 21,672 | 10,810,468 |
| `sectors` off | 2,300,780 | 313,344 | 268,612 | 21,152 | 10,792,484 |

Off, no sector symbol is linked and nothing is reserved; the 824 bytes of code are the loader's
checks. On, the 17,984 bytes of .bss are mostly the reader thread's 16 KiB stack. The `off` row
was measured before the profile reports were held during reads (R-067).

On the IOP, a build with both streamed music and sectors starts a second server thread in the
sound module, with a 2 KiB stack, for the reader's lock. Other builds have the same module as
before.

A scene with sectors takes, fixed when it loads:

- **EE**: `slots x largest sector group`, rounded up to 64 bytes, in the 9 MiB PAK buffer behind
  the resident part and the scene group.
  The scene arena holds under 200 bytes of state for them plus one byte per entity.
- **GS**: `slots x (largest sector's texture pages + CLUT pages)` of 8 KiB, behind the scene's
  textures.

The cooker refuses a scene that does not fit either, and the console checks both again when the
scene loads. The `P2E mem` line's `pak=` figure includes the slots and does not change as
sectors come and go. In the level of `tests/emulator/sectors.mjs` two slots of 862 KiB and
280 KiB of GS memory give `pak=1787904/9437184`.

## Particles, sky and decals (M-045)

Sizes of the runtime template (PS2Build, gcc), 2026-12-16. `game.elf` includes debug
information; the sections are what is loaded.

| Build | `game.elf` | .text | .data | .rodata | .bss |
|---|---|---|---|---|---|
| Before M-045 (`840f90c`) | 2,391,220 | 327,080 | 269,092 | 21,672 | 10,810,468 |
| `particles` on (default) | 2,463,608 | 336,664 | 269,092 | 21,896 | 10,811,620 |
| `particles` off | 2,402,928 | 328,568 | 269,092 | 21,736 | 10,810,468 |

Off, no particle symbol is linked and nothing is reserved; the 1,488 bytes of code are the sky,
the placement call and the loader's checks. On, the 1,152 bytes of .bss are the image corners of
one batch of world particles.

A scene with particle emitters takes from its arena, fixed when it loads, for each emitter and
its maximum: 148 bytes a particle in the world (28 of state, six vertices of 20) and 68 on the
canvas (two vertices of 20). 512 world particles are 74 KiB. A scene without emitters takes
nothing.

A scene with a sky holds a sphere of 1,584 vertices, 76,448 bytes of the resident PAK, and the
panorama in GS memory like any other texture: 512x256 is 512 KiB as RGBA32 and about 128 KiB
indexed.

A decal is an ordinary mesh instance.

## Arcade vehicles (M-046)

Sizes of the runtime template (`staged.yaml`, PS2Build, gcc), 2026-12-16, the three built in
folders with paths of equal length. `game.elf` includes debug information; the sections are what
is loaded. **Stripped** is the same file without symbols and debug data.

| Build | `game.elf` | stripped | .text | .data | .rodata | .bss |
|---|---|---|---|---|---|---|
| Before M-046 (`ee5241d`) | 2,463,252 | 633,200 | 336,664 | 269,092 | 21,896 | 10,811,620 |
| `vehicles` on (default) | 2,606,824 | 651,248 | 354,520 | 269,092 | 22,056 | 10,811,620 |
| `vehicles` off | 2,464,108 | 633,200 | 336,672 | 269,092 | 21,912 | 10,811,620 |

Off, no vehicle, race, driver or chase symbol is linked and nothing is reserved.

A scene with vehicles or a track takes 5,120 bytes of its arena, fixed when it loads, whatever
their number: 120 bytes of state for each of 8 cars and the 128 track points with their gate
directions, lengths and turn radii. A chase camera alone takes nothing. In the PAK a vehicle is 56 bytes, a
track point 12 and a chase camera 20, and every scene header grew by 28 bytes. Nothing is
allocated while the race runs.

## Racing template (M-047)

`p2cook budget` on the new project: GS textures 112 KiB and 8 KiB of palettes of 1296 KiB, SPU2
46 of 1536 KiB, loaded data and PAK 972 of 9216 KiB, scene arena 110 of 512 KiB, 96 of 512
particles, 5,021 triangles in the first view (budget 15,000) and 25 texture switches (48). No
warnings.

On the console build in PCSX2 (`racing.mjs`, 2026-12-17; the test's profile build, which adds its
driver to the game): `.text` 378,136, `.data` 269,092, `.bss` 10,813,028 bytes; EE heap 5,276 of
524,288; stack 12,312 of 131,072; scene arena 113,472 of 524,288; PAK 995,328 of 9,437,184; IOP
1,427,200 bytes free at the lowest sample. The GS held 114,688 bytes of textures and 8,192 of
palettes with no upload during the race.

## Network racing client (M-056)

The Racing template with the Network feature and the startup scene `scenes/online.p2scene`, built
by `network.mjs` (`P2E_NETWORK_ONLY=race`), 2026-12-17. The build defines `P2E_NET_RACE`: the arena's
`netarena.c`, `predict.c`, `interpolate.c` and `lagcomp.c` are not linked, the race client
(`netrace.c`) is. The console's own report of the loaded image, in PCSX2 (emulator figures; the
build adds its test driver, which wraps the vehicle calls), compared with the single-player racing
build of M-047 above:

| | Racing, single player (M-047) | Racing, network client (M-056) |
|---|---|---|
| `.text` | 378,136 | 480,896 |
| `.data` | 269,092 | 330,496 |
| `.bss` | 10,813,028 | 10,631,076 |
| `game.elf` with debug information | not recorded | 3,100,112 |
| EE heap high-water, of 524,288 | 5,276 | 14,044 (the same at the first and last sample: no growth) |
| Main stack used, of 131,072 | 12,312 | 12,800 (the same at the first and last sample) |
| Scene arena, of 524,288 | 113,472 | 81,008 |
| PAK | 995,328 | 933,888 |
| IOP free, lowest | 1,427,200 | 1,317,632 |

Code grew by about 100 KiB (lwIP, the client, the protocol and the race profile, as in M-048) and
data by 60 KiB (embedded IOP modules and lwIP's pools). `.bss` is smaller than the single-player
build's because the arena's static block is not linked. The two scenes' sizes differ (the online
scene has the net interface and HUD, and the cooked PAK holds both scenes). The history and replay
state are fixed arrays: 64 commands of history, 24 replayed, 8 snapshots of other cars. No
allocation at run time. Not measured on hardware.

## Network client (M-048)

The arena template built from `staged.yaml` with PS2Build GCC, without the Network feature and
with it, 2026-12-17. `game.elf` includes debug information; the sections are what is loaded.

| Build | `game.elf` | stripped | .text | .data | .rodata | .bss |
|---|---|---|---|---|---|---|
| `network` off (default) | 2,676,708 | 670,832 | 373,504 | 269,092 | 22,728 | 10,811,620 |
| `network` on | 3,044,600 | 815,856 | 475,232 | 308,260 | 26,760 | 11,042,404 |

About 373 KiB more is loaded: EE lwIP, the client and protocol, the views' second copy of the
match's state and lwIP's static pools, and 39 KiB of embedded IOP modules (`ps2dev9`, `netman`,
`smap`) in `.data`. A build without the feature links none of it.

In PCSX2 (emulator figures, `network.mjs`, whose build adds its driver):

| | off | on, during a match |
|---|---|---|
| EE heap high-water, of 524,288 | 3,484 | 10,908 to 14,876 across runs |
| Main stack used, of 131,072 | 12,312 | 12,960 |
| IOP free | 1,427,200 | 1,191,936 (235,264 less) |
| Frame work, average / worst | | 1.21 ms / 3.10 ms |
| Late frames while connected | | 0 of 2,519 |

The largest datagram the console sent was 76 bytes; the protocol bounds one at 1200. Queues are
bounded by EE lwIP's message pool and packet buffers. None of this is measured on hardware.

## Prediction, interpolation and four players (M-049)

The same two builds as above, 2026-12-17.

| Build | `game.elf` | stripped | .text | .data | .rodata | .bss |
|---|---|---|---|---|---|---|
| `network` off | 2,692,452 | 671,600 | 373,976 | 269,092 | 22,976 | 10,811,620 |
| `network` on | 3,134,920 | 831,728 | 490,920 | 308,260 | 27,064 | 11,053,348 |

Against M-048, a build without the feature grew by 472 bytes of code (the fourth actor slot, the
shared movement call and the shot judge's hook). With it, code grew by 15,688 bytes and `.bss` by
10,944: the client's command history and replay world, and the snapshots it draws between. The
PS2 client's one static block, which holds all of that, is 16,536 bytes. The server's
lag-compensation history is not linked on the console.

In PCSX2 (emulator figures, the `network.mjs` step of the full suite, whose build adds its
driver; one run of each):

| | two players | two, 10% loss and 40 to 60 ms added | four, 5% loss and 30 to 40 ms added |
|---|---|---|---|
| Frame work, average / worst (us) | 1,496 / 3,734 | 1,436 / 5,069 | 1,535 / 4,779 |
| Prediction, one call, average / worst (us) | 194 / 1,725 | 229 / 3,543 | 199 / 2,534 |
| Interpolation, one call, average / worst (us) | 45 / 138 | 43 / 142 | 58 / 184 |
| Late frames | 0 of 2,251 | 0 of 2,019 | 0 of 2,339 |

The calls timed are the command, reconcile and draw calls of prediction and the push, advance and
write calls of interpolation; reconciling replays the commands the server has not applied, so its
cost grows with the round trip, and the averages vary between runs (an earlier run measured 429 us
with loss). EE heap high-water was 14,300 of 524,288, main stack at most 12,960 of 131,072, the
scene arena 60,608, and IOP free 1,191,936, as with M-048. None of this is measured on hardware.

## Co-op role-playing client (M-050)

The role-playing template built from `staged.yaml` with PS2Build GCC, without the Network feature
and with it, 2026-12-17. The feature no longer needs 3D, and these builds have none.

| Build | `game.elf` | stripped | .text | .data | .rodata | .bss |
|---|---|---|---|---|---|---|
| `network` off | 2,399,360 | 618,944 | 326,552 | 269,076 | 22,112 | 10,191,652 |
| `network` on | 2,728,916 | 766,400 | 430,696 | 308,244 | 26,232 | 10,428,452 |

About 375 KiB more is loaded, most of it EE lwIP, its pools and the IOP modules, as for the arena.

In PCSX2 (emulator figures; the off column is `rpg.mjs`, the on column `network.mjs`, each with its
own test driver):

| | off | on, during a game |
|---|---|---|
| EE heap high-water, of 524,288 | 4,444 | 12,444 |
| Main stack used, of 131,072 | 9,736 | 10,320 |
| Scene arena used | 19,104 | 19,104 |
| IOP free | 1,427,200 | 1,191,936 (235,264 less) |
| Frame work, average / worst (us) | | 663 / 2,684 |
| Late frames while connected, outside a scene load | | 0 of 12,463 |

A scene change took one frame (16.7 ms at most) in these runs, over `host:`. Each client holds one
decoded snapshot (under 1 KiB) and the smoothing points of up to 50 moved things; the server keeps
one world and four recent sounds. A message is at most 832 bytes and the sample's largest was 275.
None of this is measured on hardware.

## Long network sessions (M-051)

PCSX2, 2026-12-17, not hardware. The console's `P2E mem` line, once a second, over 30 minutes of
each game with a bad network and three runs of its server: co-op with 63 scene loads and 12
reconnections, the arena with four players and 23 reconnections.

| | Co-op at boot | highest and at the end | Arena at boot | highest and at the end |
|---|---:|---:|---:|---:|
| EE heap high-water, of 524,288 | 2,844 | 11,036 | 4,636 | 12,828 |
| Main stack used, of 131,072 | 5,856 | 10,320 | 6,160 | 13,024 |
| Scene arena used | 19,104 | 19,104 | 60,608 | 60,608 |
| Scene package in use | 284,672 | 292,864 | 1,142,784 | 1,142,784 |
| IOP free | 1,427,200 | 1,191,936 | 1,427,200 | 1,191,936 |

Heap and IOP free reached their values when the network first started and did not move again;
the arena's stack took its last 48 bytes in the fourteenth minute. The co-op package figure
follows the scene that is loaded (284,672, 286,720 or 292,864), the same three from the first
minute to the last. The server's session is 1,056 bytes, of which the half-open handshakes added
16.

## Other domains

Inventory IOP resident code, module heaps, threads, SIF queues, file caches
and rings for each boot path before granting additional memory. In SPU2
reserve driver, effect and stream areas before samples. VU code and data
must fit independently. See [VU1 slot arithmetic](RENDERING_ARCHITECTURE.md).
Scratchpad users need a scoped reservation with explicit return after DMA.
No allocations in these domains are inferred from EE heap statistics.
