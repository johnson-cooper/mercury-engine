# PS2 memory budgets

Use [separate retail limits](PS2_HARDWARE.md). Track reserved capacity, current
use, peak simultaneous use, alignment waste and failed allocations per domain.
An uninstrumented value is unknown. A budget is a design input.

## Probe evidence

For the [GCC heartbeat build](HARDWARE_VALIDATION.md) on 2026-12-13

| Quantity | Bytes | Basis |
|---|---:|---|
| ELF on disk with debug info | 903,788 | File length |
| One PT_LOAD at 0x00100000 | 168,324 file / 203,332 memory | EE readelf, includes segment padding |
| Text / data / BSS | 161,904 / 6,124 / 34,884 | EE size, section totals only |
| GIF storage / pad DMA area | 512 / 256 | Static arrays in BSS, included above |
| GIF payload per present | 384 | 24 quadwords checked before submission |
| GS color surfaces | 2,293,760 | Calculated from two 640×448 CT32 allocations |
| GS depth and textures | 0 | No allocation in the probe |

The installed startup linkfile places text at 1 MiB and provides a default
128 KiB stack and `_heap_size = -1`. This is not a bounded game heap.
The probe uses no explicit dynamic allocation. SDK startup, libc, RPC and stack
peaks, free EE RAM, IOP free memory and SPU2 usage were not measured. Do not
sum the ELF, segment, section and BSS rows.

## EE envelope for the first scene

The specification's initial split sums to 32 MiB. Keep it adjustable. For
the whole-PAK loader plan the following **example ceilings**, in MiB

| Region | Ceiling | Accounting |
|---|---:|---|
| System and image | 5 | First MiB, PT_LOAD including BSS, stacks, SDK and bounded startup allowance |
| Scene | 3 | World arena, transforms, mutable components and handles |
| Geometry and texture data | 9 | Includes PAK resident payloads once, headers, padding, staging and residency records |
| Audio and I/O | 2 | EE rings, pending SIF and filesystem buffers |
| Renderer | 2 | Command buffers, visibility, clipping scratch |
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
| Probe, double CT32 | 280 | 1,856 |
| Double CT32 + Z32 or Z24 | 420 | 736 |
| Contract, double CT32 + Z16S | 350 | 1,296 |
| Alternative, double CT16 + Z16 | 210 | 2,416 |

A 512² CT32 map consumes 1,024 KiB, leaving only 272 KiB in the contract
layout before other allocations. A second such texture cannot coexist.
Later T8 at that size takes 256 KiB plus a 256-entry CT32 palette of
1 KiB. T4 takes 128 KiB plus a 16-entry palette of 64 bytes that needs
at least a block if allocated separately. Include CLUT layout, mip levels,
temporary render targets and fragmentation. Reject impossible working sets
during cooking and at load. Evict only unpinned completed resources.

## Other domains

Inventory IOP resident code, module heaps, threads, SIF queues, file caches
and rings for each boot path before granting additional memory. In SPU2
reserve driver, effect and stream areas before samples. VU code and data
must fit independently. See [VU1 slot arithmetic](RENDERING_ARCHITECTURE.md).
Scratchpad users need a scoped reservation with explicit return after DMA.
No allocations in these domains are inferred from EE heap statistics.
