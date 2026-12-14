# PS2 reference audit for T-002

Inspected 2026-12-13 from fresh clones outside this worktree. For the ports,
used blob-filtered clones and read selected technical sources with `git show`,
branch history and diffs. No reference files were changed or copied into this
project. The only linked dependencies in the proof come from the installed
PS2Build suite. This is a source review, not a build or hardware test of the
references. Performance and stability reports from their maintainers remain
unverified here.

T-003 uses the installed SDK's graph, DMA, pad, debug and math libraries.
The SDK startup routine `__init_cwd` in `libcglue/src/cwd.c` establishes
the working directory from the boot path. The [backend](../RENDERING_ARCHITECTURE.md)
owns GS allocation, GIF and VIF packets and VU1 code. No additional engine
source or port assets were imported.

## Source register

The repository links pin the exact trees reviewed. License labels describe
the inspected notices, not a grant over third-party content or converted assets.

| Repository and branch or tag | Commit | License evidence and reuse decision |
|---|---|---|
| [ps2build/ps2build v2026.11.11](https://github.com/ps2build/ps2build/tree/d71f7763301b6e271e09425f5e7090a8dd604088) | `d71f7763301b6e271e09425f5e7090a8dd604088` | Root CC0-1.0, separate component licenses. Use installed CLI. |
| [ps2build/sdk-core v2026.11.11](https://github.com/ps2build/sdk-core/tree/053450c3f2dc5c8e6e67075801950fe5a922c2f6) | `053450c3f2dc5c8e6e67075801950fe5a922c2f6` | AFL-2.0 root and selected PS2SDK package manifests. Linked via SDK. |
| [ps2dev/ps2sdk](https://github.com/ps2dev/ps2sdk/tree/f59ffda0353e847c113978693cf4bce13bf6c22b) | `f59ffda0353e847c113978693cf4bce13bf6c22b` | AFL-2.0 root, check individual packages. Use packaged equivalents. |
| [ps2dev/gsKit](https://github.com/ps2dev/gsKit/tree/19e43bcfb40a1ab76feab170385334122e0fe648) | `19e43bcfb40a1ab76feab170385334122e0fe648` | AFL-2.0 root and reviewed core files. Candidate library, not linked. |
| [ps2dev/ps2gl](https://github.com/ps2dev/ps2gl/tree/881fbae441c69ef1c8b40316e4054b670d364abc) | `881fbae441c69ef1c8b40316e4054b670d364abc` | LGPL-2.1 per COPYING and renderer headers. Study only. |
| [h4570/tyra](https://github.com/h4570/tyra/tree/b4be27a2f6f9bde4f3240cb3f3bfb70f18c1e050) | `b4be27a2f6f9bde4f3240cb3f3bfb70f18c1e050` | Apache-2.0 in reviewed engine headers and README text. No root LICENSE at this tree, inconsistent MIT badge label. Verify each file before reuse. |
| [doctorspider42/tyraX](https://github.com/doctorspider42/tyraX/tree/56498049fcc7399d648593c48de4e482081a409f) | `56498049fcc7399d648593c48de4e482081a409f` | Apache-2.0 plus NOTICE, generated-template exception and separate third-party licenses. Study only. |
| [johnson-cooper/GEN1PS2 main](https://github.com/johnson-cooper/GEN1PS2/tree/2a6a4c4d0de97a8dac35348f3821a84037fdaa78) | `2a6a4c4d0de97a8dac35348f3821a84037fdaa78` | LICENSE.MD specifies GPLv3 with section 7 terms, attribution and launcher exclusions. Study only. |
| [johnson-cooper/2004sp-ps2port ps2-hardware-integration](https://github.com/johnson-cooper/2004sp-ps2port/tree/1be093d7207c5255252f7a1de3f80a26f42c61d9) | `1be093d7207c5255252f7a1de3f80a26f42c61d9` | No root license found. Third-party driver license is local to that code. Reuse unverified, study only. |
| [johnson-cooper/vril-engine ps2-port](https://github.com/johnson-cooper/vril-engine/tree/89db060fe9e6aba50943dee5d517ef6f9054d49f) | `89db060fe9e6aba50943dee5d517ef6f9054d49f` | Root GPLv2, `gs_core.c` says GPL-2.0-or-later. Study only. |
| [johnson-cooper/cod4ps2 main](https://github.com/johnson-cooper/cod4ps2/tree/8c9be89e8abfc92e6c26a1566f0234f9bba8218f) | `8c9be89e8abfc92e6c26a1566f0234f9bba8218f` | GPL-3.0-only per README and LICENSE. Study only. |
| [johnson-cooper/ssb-decomp-re fix/ps2-hardware-iop-boot](https://github.com/johnson-cooper/ssb-decomp-re/tree/be273112ebbdf2d5dd4f0da41d8fbe58512af3b3) | `be273112ebbdf2d5dd4f0da41d8fbe58512af3b3` | No root license found. Reuse unverified, study only. |

Default-branch reconnaissance also checked 2004sp `673657249ef18526e6c33a3d4381953c132c2782`,
vril `aaa474061bff5d0e3aa471ac01f5f0e01b4fca31` and ssb
`3b47e02583b07c6fdc415d2d16e4aa577e4af33b`. The listed feature branches
contain later hardware work or, for vril, the actual PS2 platform directory.
Verify branch tips before repeating this review.

For redistribution, inventory the exact package versions, startup objects,
libm, C and compiler runtimes and any IRX separately. Retain source notices,
mark modifications and review AFL attribution, Apache notices and any LGPL
static-link relinking obligations before shipping. The runtime does not bundle
SDK sources or ROM modules. Binary redistribution review remains pending.

## Build, SDK and rendering sources

**PS2Build.** `internal/config/config.go` defines the accepted fields.
`internal/buildgraph/embed.go` selects VCL or dvp-as and derives object
names. `internal/explain/content.go` describes the VSM case but omits the
working VCL path. Tested both plus IOP embedding. See [build evidence and
generator rules](../BUILD_SYSTEM.md) for exact commands, MCP and path hazards.

**PS2SDK and sdk-core.** In the installed release's source tree,
`core/graph/src/graph.c` selects region and field mode and uses two filtered
read circuits. `core/draw/src/draw.c` emits a 15-register environment plus
tag and separate FINISH. `draw2d.c` emits a three-quadword REGLIST sprite.
`core/dma/src/dma.c` synchronizes the normal source range, and
`core/pad/src/libpad.c` reads DMA-backed reports after RPC setup. Upstream
`ee/draw/samples/vu1/main.c` alternates packet2 chains, unpacks constants
and separate position and ST streams via VIF1 and starts the program.
`draw_3D.vcl` uses clipping flags, perspective division, FTOI4 and XGKICK.
`ee/graph/src/graph_vram.c` is a word-based advancing allocator whose free
operation rewinds a pointer. Its packed-size shifts can undercount tiny
indexed images. Use it for known surfaces and budget textures by blocks.
Keep VU upload, DMA source lifetime and GS completion separate.

**gsKit.** `ee/gs/src/gsCore.c` submits double-buffered GIF chains via
dmaKit and uses FINISH for synchronization. `gsTexture.c` distinguishes
EE size from GS block geometry. `gsTexManager.c` splits/merges free blocks
and weights past use for eviction. `gsInit.c` adjusts 16-bit depth variants
for the color format. Useful for 2D and cross-checking allocations. It does
not supply the proposed VU1 mesh pipeline. A second allocator and dynamically
managed metadata complicate deterministic ownership.

**ps2gl.** `src/immgmanager.cpp` selects renderers,
`src/indexed_renderer.cpp` builds VIF packets, unpacks indices and vectors
and issues MSCAL, and `vu1/indexed.vcl` emits via XGKICK. Indirection is
implemented upstream of the GS. `src/texture.cpp` binds CLUTs for indexed
formats and `src/gsmemory.cpp` manages GS memory. Consider indexed VU
processing only after comparing traffic against expanded lists. Avoid
adopting the GL translation layer and its dependency and license burden.

**Tyra.** Under `engine/src/renderer`, `core/paths/path1/path1.cpp` builds
packet2 microprogram uploads, double-buffer configuration and finish packets.
`3d/pipeline/static/core/programs/cull/stapip_cull_td_vu1.vclpp` computes
stream and kick addresses in VU memory, with a distinct culling path. Static
and dynamic shader families trade code footprint and program switches for
specialization. `core/texture/renderer_core_texture.cpp` reuses buffers by
texture ID but clears the whole resident list when the next allocation would
consume available space. The sender handles texel and CLUT allocations and
PATH3 uploads. Preserve material grouping. Avoid full-pool churn and avoid
assuming an asynchronous packet can be freed immediately after dispatch.

**tyraX.** `src/vugen.cpp` models VU memory and emits CLIP, conversion and
XGKICK operations. `src/vucap.cpp` decodes VIF commands, useful for a future
submission debugger. Its vendored Tyra fork differs materially from upstream.
`vendor/tyra/engine/src/renderer/core/paths/path1/path1.cpp` uses frame
submission wrappers and VIF1 double buffering. The corresponding
`inc/renderer/core/paths/path3/path3_fence.hpp` drains pending VIF DIRECT
sprites before GIF operations can overtake them. The fork's
`renderer_core_texture.cpp` selects cold victims and traces uploads and
evictions per texture. Adopt explicit ordering and diagnostics. The
`.vclpp` preprocessing, custom tools and vendored fork would require a
port and separate license review. The template exception does not extend
to the engine or other dependencies.

## Port findings and history

**GEN1PS2.** `ps2.yaml` builds Lua as an EE library and links gsKit, pad
and audio, with storage modules embedded. `native/ps2/main.c` uses small
allocation size classes, stable-state pad reads, a generation-tagged VRAM
pool with queue drain before recycling, CPU atlas recoloring and REGION_REPEAT
for repeated 8×8 ground tiles. `audio.c` mixes resident effects and streamed
mono PCM into bounded audsrv writes. `bootdev.c` handles distinct boot
prefixes. `tools/ps2_asset_packer/bytecode_pack.lua` requires matching
numeric types on host and target. `docs/PS2_PERFORMANCE.md` isolates mod
hook and per-frame lookup costs under PCSX2. [2a6a4c4](https://github.com/johnson-cooper/GEN1PS2/commit/2a6a4c4)
reports simulation freezing while rendering continued when a 32-bit
microsecond clock wrapped. Count simulation and presents separately, and
soak past the first wrap. No verified optimization revert found on this head.

**2004sp-ps2port.** `ps2.yaml` selects EE -O1 and a separate -Os rs2midi
IOP target. `src/world3d.c` ties scene arena lifetime to a bounded terrain
window. `src/platform/ps2.c` contains pad polling, MMCE recovery and a
conditional GS raster path. `src/ps2_gs_raster.c` caps the queue at 4,096
triangles and batches 32 at a time with overflow reporting. Its default
enablement is unverified. `src/platform/ps2_music.c` retains an asynchronous
SIF packet until completion. Avoid synchronous tiny reads and reuse of
pending buffers.

- [e17686c](https://github.com/johnson-cooper/2004sp-ps2port/commit/e17686c)
  records a reported hardware improvement from remote-player LOD and a
  title-screen crash under -O2. This is project-specific evidence.
- `a291529` tested 102×102 terrain residency and `fea2b9a` restored 80×80.
  `c860573` reversed NPC array reclamation, `4970b83` backed out duplicate
  viewport storage sharing and `a1cc337` reversed the span font rasterizer.
  `2702a1b`, `d9ff5fb` and `fb5e197` restored files after audio regressions.
  `61f9874` removed mouse/keyboard changes. Preserve ownership and isolate
  one compiler, memory, driver or presentation change per hardware trial.

**vril-engine.** `ps2.yaml` separates an EE graphics library, the EE program
and nzpsnd IRX. Under `source/platform/ps2`, `gs/gs_core.c` transforms on
EE, clips only when needed with bounded scratch and emits 12.4 projected
vertices to alternating GIF chains. Texture uploads reference payloads
through DMA and use a VRAM ring. `gs/gs_texture.cpp` retains shared or
private indexed palettes and CT16/32 images. `gs/gs_surface.cpp` tracks
lightmap changes. `ps2_input.c` separates stick dead zones and menu repeat.
`ps2_iop.c` groups drivers by device. `iop/nzpsnd/nzpsnd.c` feeds SPU2
from an IOP ring over SIF. `decec93` handles BDM renumbering, `7558f43`
selects memory-card services by boot path, and `89db060` corrects stale
cached model pointers. Use generation checks on evicted resources. No
verified PS2 VU1 path or performance revert in the inspected history.
Earlier VFPU reverts concern a different platform.

**cod4ps2.** The EE target compiles C with generated microcode headers.
`src/renderer/vu1_world.c` builds REF chains, uses MPG, DIRECT, V4_16
positions, V2_16 UVs and V4_8 colors, then MSCAL. `vu1_world_pipe2.vsm`
schedules groups of four in two passes with a 72-vertex maximum. Its
packing and divisibility constraints differ from v1 float streams.
`scene.c` builds spatially ordered visibility groups, prioritizes solid
and alpha passes, budgets EE clipping, tracks mip residency and has a flat
fallback for missing textures. `docs/PERFORMANCE.md` separates emulator
and console observations. `74b07c5` addresses a console boot crash under
memory pressure. `47838ac` changes the default program, `f255648` adds a
time cap and `8c9be89` exposes a triangle cap. Keep a reference path and
measure wait time independently from submitted work. No explicit revert
was identified in this short branch history.

**ssb-decomp-re.** `ps2/ps2.yaml` links EE libraries and embeds services.
`ps2/tools/build_assets.py` builds a versioned pack with distinct numeric
and raw payload handling. `ps2/src/input/pad.c` maps slots and stick
thresholds. `memory/arena.c` accounts for static scene space,
`renderer/texcache.c` stages indexed pixels and CLUTs in a ring, and
`audio/spu.c` uses offline ADPCM and batched voice updates. `platform/iop.c`
preserves host services and defers sound. `platform/crash.c` uses a private
stack and captures fault registers and recent logs.
[974199b](https://github.com/johnson-cooper/ssb-decomp-re/commit/974199b)
records an animation halfword conversion fix, reversal of a rumble bitfield
change and scene reload state repair. `452fb73` preserves SIF DMA state,
`a46181d` addresses module residency, `3098964` instruments scan-out races
and `d48b1be` corrects framebuffer stride. Test both actual storage stride
and display timing. A correct-looking emulator frame can miss these defects.

## Decision

Use PS2Build core libraries plus project-owned bounded submission. Test
direct float streams first. Gate packed formats, residency heuristics and
asynchronous overlap on traceable workload measurements and console results.
See [rendering decisions](../RENDERING_ARCHITECTURE.md) and
[hardware validation](../HARDWARE_VALIDATION.md).
