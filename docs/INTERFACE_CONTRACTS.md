# Interface contracts

Version 8 adds PAK 6 metadata and stable entity lookup to the existing runtime interfaces.
The integration coordinator owns changes. Sections marked **planned** describe agreed future work.
The headers are normative; this file explains them.

- Cooked layout: `runtime/common/include/p2e/format.h`
- Runtime, math, input, renderer: `runtime/common/include/p2e/runtime.h`
- Gameplay API for project scripts: `runtime/common/include/p2e/game.h`
- Save data and platform storage: `runtime/common/include/p2e/save.h`

## Ownership

| Path | Owner |
|---|---|
| `runtime/common/**`, `editor/**`, `tools/asset_cooker/**` | Coordinator or assigned Codex worker |
| `runtime/ps2/**` | Assigned Codex worker |

A task may delegate part of this; `docs/orchestration/WORKERS.md` lists each task's paths.

Hardware-oriented cooking (swizzling, palettes, VU batch layout) is Codex's to design; it
lands in the cooker through a format change agreed here.

## Conventions

- Right-handed world, +Y up, camera looks down -Z. 1 unit = 1 metre.
- Column-major matrices, `v' = M v`, translation in `m[12..14]`. Rotations are unit
  quaternions at runtime, degrees in editor JSON (applied X, then Y, then Z).
- Texture coordinates start top-left, +V down.
- 2D: pixels on a 640x448 design canvas, origin top-left, +Y down. A PAL or other output
  mode scales or letterboxes this canvas; that is the platform's job.
- Vertex and tint colours: 255 = 1.0. Texture alpha in cooked data: 128 = opaque (GS native).
- Textures are sampled bilinear with repeat.
- Triangles are counter-clockwise seen from the front. Back faces are not drawn unless the
  instance has `P2E_MAT_DOUBLE_SIDED`.
- 3D aspect ratio is 4:3 regardless of framebuffer pixel dimensions.

## Frame

The platform owns the loop. After every `p2e_world_init` it calls
`p2e_world_bind(world, p2e_behaviours, p2e_behaviour_count, &game)`, `game` being one
`P2eGame` zeroed at boot. Then, per frame:

1. Poll input.
2. `p2e_world_update` at a fixed 1/60 s step, at most 4 catch-up steps (excess time is
   dropped), each followed by `p2e_save_service`.
3. Pass the world to `p2e_mixer_update` (C16) and apply what it returns; it takes the queued
   sounds, counted steps and volume changes.
4. If `world->next_scene != P2E_NONE`, load that entry with `p2e_world_init` (it may equal
   the current one: a restart). Do this after step 3, which holds the exit's own sound.
5. Clear to `scene->clear_color`, call `p2e_world_draw`, present.

Meshes draw first, with depth test, through the first visible camera: `set_view` once, then
`draw_mesh` per visible instance, opaque ones first and blended ones back to front. Shared
code skips instances whose bounding sphere is outside the view (near, far, sides); the
backend still has to clip what partly crosses it. The 2D items follow back to front with
depth test off and alpha blending on:

- `draw_quads`: 1 to 64 axis-aligned quads sharing a texture and tint, already clipped to
  the canvas. `u0 > u1` mirrors. This is the common path (tiles, sprites, text).
- `draw_sprite`: one rotated sprite. It may leave the canvas, so the backend clips it.

A sound entry is SPU2 ADPCM (`P2eSoundHeader`, mono). `scene->music` is a looping entry or
`P2E_NONE`; keep it playing across a scene change that names the same entry. All sounds of
a PAK fit in `P2E_SPU_SAMPLE_BYTES` together, so a backend may upload them all at start.

The PS2 audio backend is behind `runtime/ps2/ee/audio.h`: `audio_init`, `audio_scene`,
`audio_update`.

## Memory and errors

The portable runtime never allocates and never does I/O. The platform loads the PAK into one
16-byte aligned buffer, calls `p2e_pak_open` (which validates everything), sizes the world
arena with `p2e_pak_world_memory` (the largest scene), and keeps both alive while running.
Every failure returns a `P2eResult`; the platform must show it, not continue.

Capacities are the `P2E_MAX_*` values in `format.h`. Running out of sound events in one
frame drops the extra sounds; nothing else is dropped silently.

## 3D materials, light and fog

`P2eEnvironment` (in the view) and the `P2E_MAT_*` flags of each draw are defined in
`format.h`; the desktop shader in `editor/viewport/renderer.cpp` is the reference for how
they combine:

1. Vertex colour = mesh colour stream (white if `color_offset` is 0) x instance colour. With
   `P2E_MAT_LIT`, also x `ambient + sun_color * max(0, dot(n, sun_direction))`, `n` being the
   world normal (assume uniform scale). Clamp to 1.
2. Modulate the texture. `ALPHA_TEST` discards texels below half alpha. `BLEND` is source
   over, `ADDITIVE` adds; neither writes depth.
3. Fog, linear in view depth, per vertex, unless `NO_FOG`. Additive meshes fade to black.

Static lighting (point lights included) is baked by the cooker into a per-instance copy of
the mesh with large triangles split, so it costs the console only a colour stream.

Meshes: non-indexed triangle lists in separate position, UV, normal and optional RGBA8
colour streams, sorted so each batch of `batch_vertex_count` is compact, with one bounding
sphere per batch at `batch_bounds_offset`. `batch_vertex_count` is a multiple of 12 (triangles,
and 16-byte aligned colour batches for DMA); the loader rejects anything else.

## 3D collision and first-person play (shared)

The cooker writes static collision as world-space triangles in an x/z grid
(`P2E_ASSET_COLLISION`); moving colliders are boxes (`P2E_SEC_COLLIDER`).
`collision.c` offers ray and sphere queries, `fps.c` the character controller (left stick or
D-pad walks, right stick looks, cross jumps, square uses). Triggers gain a switch kind, a
"press square" flag and a "needs every collectible" flag; a switch starts its target's
triggered mover once.

## 2D gameplay (shared, not per platform)

Tile collision (solid, one-way platform, hazard) and 2D player movement live in
`runtime/common/src/player2d.c`. The tick, moving objects, triggers and camera are in
`world.c`. The shared sprite and text drawing code is in `render.c`. Backends draw,
play sound and read the pad, so the console and editor share gameplay behavior.

## Scene groups and streamed sound

`[0, resident_size)` of the PAK stays in memory: header, entry table, every scene, assets
used by more than one scene, and sounds held in SPU2 memory. Each scene's other meshes,
textures, tilemaps and collision form one group (`group_offset`, `group_size` in its header),
and streamed sounds follow the groups. Groups and streamed data start on 2048-byte
boundaries.

A platform either loads the whole file (then everything below is automatic) or:

1. reads the header, then exactly `resident_size` bytes, and calls `p2e_pak_open`;
2. before `p2e_world_init` of a scene, asks `p2e_pak_scene_group`; if the group differs from
   the loaded one, reads it over the previous one and calls `p2e_pak_load_group`;
3. drops every pointer to the previous group's assets: `p2e_pak_blob` returns NULL for them.

`p2e_world_init` fails with `P2E_ERR_NOT_LOADED` if step 2 was skipped. A restart of the same
scene reads nothing.

A sound with `stream_offset` set is scene music over 256 KiB of ADPCM: its blob is the header
alone, its samples are `data_size` bytes at that file offset, encoded to loop, and it takes no
SPU2 sample budget. The platform streams it with bounded buffers and without stalling a frame.

`p2e_pak_scene_textures` lists the textures a scene draws with (the resident ones it uses and
its group's). The console keeps only those in GS memory and replaces the set when the scene
changes, so the texture budget is per scene, and the cooker enforces it per scene.

## Meshes: levels of detail and clusters

A mesh instance may name a `P2eLod`: up to two coarser meshes used from a distance on
(distance from the camera to the instance's bounding sphere centre) and a cull distance. The
mesh section is cooked in runs of up to 16 nearby instances (`P2eCluster`) with equal
materials adjacent; the shared runtime culls a run as a whole and keeps each run's box
current as things move. Neither changes the renderer interface: a backend just receives fewer
and coarser `draw_mesh` calls, in that order (blended ones still last, back to front).

## Resource identifiers

Editor assets have a random non-zero 64-bit ID written as 16 hex digits. IDs below 256 are
reserved for built-in procedural assets: 1 cube mesh, 2 checker texture, 3 badge sprite,
4 font (8x8 cells, ASCII 32 to 95, 16 per row).
The PAK keeps the ID in its entry table; runtime references are entry indices.

## Project files and migration

`project.p2proj` is format 3 (see Feature manifest); `.p2scene` and `.p2prefab` are format 1. Format 2 guarantees a
stable `id`, which names save data. Format 1 is still read (its `id` defaults to the project
name, which is what it named saves after). Opening a format 1 project in the editor rewrites it
after copying it to `project.p2proj.v1.bak`; `p2cook` never writes the project. A file from a
newer format is refused with a message that says so.

## Extension API

API version 1, documented in [EXTENSIONS.md](EXTENSIONS.md): `extension.json`, placeholders,
and the approval rule (SHA-256 over the whole folder). A program ending in `.c` must be inside
the extension's folder; the editor compiles that one file, with the folder's headers, and runs
the result. Adding optional keys or placeholders
keeps the version; changing what an existing one means raises it.

## Build and export

An export is a directory containing the ELF and `GAME.PAK`. The runtime reads `GAME.PAK`
from the directory it was booted from (`host:` under PCSX2). The editor generates a PS2Build
project that compiles `runtime/common` and `runtime/ps2` from `runtime/ps2/staged.yaml`.

## PS2 targets agreed with T-002 (pending hardware validation)

- VU1 input is three 16-byte float streams (48 bytes per vertex), at most 72 vertices per
  batch; normals are skipped for unlit drawing.
- Textures: linear, power of two, at most 512x512, GS alpha, PSMCT32, PSMT8 or PSMT4. The
  backend pads sub-quadword transfers in staging and reorders 256-entry CLUTs to CSM1.
- Output: interlaced field mode, 640x448, two CT32 buffers plus a PSMZ16S depth buffer,
  4:3 framing, PAL centred. That leaves 1296 KiB for textures, counted in whole 8 KiB pages
  (`P2E_GS_TEXTURE_BYTES`).
- The resident part of `GAME.PAK` and the largest scene group share 9 MiB
  (`P2E_MAX_PAK_BYTES`); the file may be 256 MiB. `CookResult::blockers` lists a broken
  limit: the desktop preview still draws, but export and `p2cook cook` refuse.
- PS2Build writes objects outside `-o` for sources reached through several `..`, so an
  export stages runtime sources beneath the build directory.

## Native gameplay

A project's `scripts/*.c` (C99) register behaviours with `P2E_REGISTER`. They are compiled,
unchanged, into the PS2 ELF and into a host library the editor preview loads. A staged PS2
build has `scripts/` beside `common/` and `ps2/`, holding the project's sources or, for a
project without any, `runtime/scripts/default.c`; `ps2.yaml` lists `scripts/*.c`.

The cooked scene names behaviours, tags and events by `p2e_hash`. Scripts have no heap: 64
bytes of state per scripted entity, 32 events and 32 timers per scene, entities fixed at
cook time (spawning enables a disabled one). A full queue counts into `dropped_events`; a
timer waits instead. `P2eGame` (64 variables) is the only state that outlives a scene.

## Saves

`p2e_save_service` carries out what scripts ask for. A platform implements `P2eStorage`:
`read` (bytes, 0 for a missing file, or a negated `P2E_SAVE_*`) and `write` (create or
replace). `read` must accept a 2049-byte capacity. Names are like `slot0a.sav`, inside a directory the platform derives from the PAK
header's `game_id`; `title` is for whatever the system browser shows. Layout, CRC, the two
alternating files per slot and read-back verification are in `runtime/common/src/save.c`.
Saves happen only on request and at most once a second.

## Indexed textures

`P2eTextureHeader.psm` is PSMCT32, PSMT8 or PSMT4 (indexed textures did not change the PAK
version). Indexed pixel data is one byte per pixel (T8) or two pixels per byte with the
left one in the low nibble (T4). `clut_offset` points at 256 or 16 RGBA8 entries in index
order, alpha GS-native. Indexed textures are at least 8 texels on each side.

GS memory is counted with `P2E_TEXTURE_PAGES` per texture plus `P2E_CLUT_BYTES` of the total
`P2E_CLUT_BLOCKS`; the runtime allocates the same way, so the editor's numbers hold.

The cooker takes the format from the asset's `.meta` sidecar: `rgba32` (default), `auto`
(lossless: T4 up to 16 colours, T8 up to 256, else CT32), `indexed8`, `indexed4` (median cut
when there are too many colours, with a warning).

## Runtime telemetry

The PS2 runtime prints one line per window of 60 frames to standard output:

```
P2E perf v=1 frame=600 scene=0 frames=60 late=0 frame_avg_us=16684 frame_max_us=16690 work_avg_us=5210 ...
```

Space separated `key=value`, values unsigned decimal, new keys may be added and readers
ignore unknown ones; a missing key means "not available", never zero.

| Keys | Meaning over the window |
|---|---|
| `v`, `frame`, `scene`, `frames` | format 1, last frame number, scene entry, frames in the window |
| `late` | frames longer than 1.5 vertical periods |
| `frame_avg_us`, `frame_max_us` | loop time including the vertical sync wait |
| `work_avg_us`, `work_p50_us`, `work_p95_us`, `work_p99_us`, `work_max_us` | loop time without the vertical sync wait |
| `update_us`, `audio_us`, `submit_us`, `gs_wait_us`, `vsync_us` | averages per frame of each part |
| `tris`, `clipped`, `culled`, `batches`, `binds`, `sprites`, `gif_qw`, `chain_qw`, `tex_upload_bytes` | largest value of any frame (`culled`: batches plus hidden meshes; `tex_upload_bytes`: uploads after start) |
| `tex_bytes`, `clut_bytes` | GS memory holding textures and CLUTs |
| `iop_free_bytes` | free IOP memory, sampled twice a second when the audio service runs (optional) |
| `stream_underruns` | music stream refills that came too late, counted since boot (optional) |

`work_*` is EE-side time, waits for VU1 and GS included; VU1 busy time is not measured.
The existing `P2E build`, `P2E ready`, `P2E mem`, `P2E scene` and `P2E ERROR` lines stay. While
music streams, `P2E audio frame= scene= starts= played= loops= underruns= read_errors= iop_free= opens= closes=`
follows each window; `P2E group load|release` and `P2E textures` lines report scene changes.

On hardware there is no console, so pressing SELECT+START writes `P2EPERF.TXT` beside
`GAME.PAK`: the `P2E build` and `P2E ready` lines, the latest `P2E mem` line and the last (at
most 120) `P2E perf` lines, in that order, from a fixed buffer. The screen shows whether the
write worked. `P2E_PROFILE=0` compiles the collection and the file out.

### Every present

The `P2E perf` window leaves out frames that save or write a report, so it cannot show those
stalls. It stays as it is. A second line covers **every** present, 60 per window:

```
P2E present v=1 frame=600 scene=0 presents=60 late=0 dropped_ticks=0 gap_avg_us=16683 gap_p50_us=16683 gap_p95_us=16690 gap_max_us=16701 save_us=0 load_us=0 report_us=0 gif_wait_us=40 vif_wait_us=900 finish_wait_us=2100 vsync_us=11200
```

| Keys | Meaning over the window |
|---|---|
| `presents`, `late` | every frame flip; `late` as above |
| `dropped_ticks` | whole 1/60 s simulation steps discarded by the catch-up limit |
| `gap_*` | time from one present to the next, nothing excluded |
| `save_us`, `load_us`, `report_us` | **total** time in the window spent in storage saves, scene loads and report writes |
| `gif_wait_us`, `vif_wait_us`, `finish_wait_us`, `vsync_us` | averages per present of each separate wait |

`P2EPERF.TXT` gains the latest window lines and one `P2E present-total v=1 presents= late=
dropped_ticks= gap_p99_us= gap_max_us=` line covering the whole run, from a fixed histogram.
`P2E mem` may gain `iop_min_free_bytes`, `iop_largest_bytes` and `iop_sample_frame`, sampled
whether or not the audio service runs.

## Diagnostic program

A separate PS2Build target, `runtime/ps2/diag.yaml` with sources in `runtime/ps2/diag/`, for a
person with a console. It links no module the normal game does not, writes nothing but its own
report, and touches a memory card only after a button press. Before each risky call it shows the
step on screen. It writes `P2EDIAG.TXT` beside its ELF and prints the same lines:

```
P2E diag v=1 step=iop result=PASS code=0 free=1433600 largest=1310720
P2E diag v=1 step=summary result=PASS pass=9 fail=0 skip=1 unknown=2
```

- `result` is `PASS`, `FAIL`, `SKIP` or `UNKNOWN`; `code` is 0 or the failing call's return.
- Further keys are numbers. Anything only a person can judge (picture, sound) is `UNKNOWN`
  until they answer on the pad, and stays `UNKNOWN` if they do not.
- Steps: `boot`, `modules`, `iop`, `memory`, `video`, `timing`, `pad`, `audio`, `storage`,
  `card`, `render`, `summary`. New steps may be added.

## Feature manifest

Implemented: project file, editor, cooker and PS2 builds (tested in PCSX2, not on a console).

`project.p2proj` format 3 adds `"features"`, an array of module names. Only modules that exist
are listed; new ones are added with their code.

| Name | Module | Needs |
|---|---|---|
| `2d` | tilemaps, sprites, text, 2D controller | |
| `3d` | meshes, VU1 path, 3D collision, first-person controller | |
| `audio` | sound effects and resident music | |
| `music-stream` | music streamed from storage | `audio` |
| `save` | memory card saves | |
| `mmce` | booting from an MMCE device | |

The shared core (entities, scripts, events, timers, input) is always present.

- A project of format 1 or 2 has every feature, so nothing changes for it. Upgrading keeps a
  backup, as format 1 to 2 does.
- An unknown name is refused: the project needs a newer Mercury.
- The cooker refuses content that needs a disabled feature and names the entity or asset.
- A PS2 build receives `P2E_FEATURE_2D`, `_3D`, `_AUDIO`, `_MUSIC_STREAM`, `_SAVE` as 0 or 1,
  and `P2E_MMCE` as today. Each defaults to 1. A disabled feature links no IRX and reserves no
  pool of its own.
- The desktop preview links everything; the cooker's refusal keeps the two in step.
- A call into a disabled feature (a script saving without `save`) fails like a missing device.

## Source layout for new modules

`runtime/common/src/*.c` is compiled into every build. A module that an offline or single-player
game must not carry lives in its own directory (`runtime/net/{include,src}` first), is staged only
for projects that enable it, and depends on the core, never the other way round. Modules inside
`common/` are gated with `#if P2E_FEATURE_*`. Nothing in either may include a platform header,
allocate, or write a host pointer or a raw platform struct into a file or a packet.

The wire format for the optional network module is in [NETWORK_PROTOCOL.md](NETWORK_PROTOCOL.md).

## PAK 6 contract (C1)

Version 6 changes the PAK and blob version together. An existing source project can be re-cooked
without changing its project or scene schema. Existing PAKs stay with their original ELF.
Version-1 saves keep their compatibility when the game and scene asset IDs remain the same.

- Append `uint32_t required_modules`, a zero `uint32_t reserved`, and `uint64_t content_hash`
  at bytes 64, 68 and 72 of the PAK header. The header becomes 80 bytes. Keep all old field
  offsets, and keep all blobs 16-byte aligned.
- `required_modules` describes cooked content. Bits 0–3 are 2D, 3D, audio and streamed music,
  matching the first four feature manifest bits. Set 2D/3D/audio when the cooker records that
  content requires that feature through its existing checks. Streamed music requires both audio
  bits. Save and MMCE remain export capabilities because they do not change cooked data and a
  disabled save backend still reports a missing device. All other bits are zero. The shared PAK
  parser rejects unknown bits, a streamed-music bit without audio, and a nonzero reserved field.
  It also rejects understated requirements identifiable from cooked entries, scenes and sound
  headers. The PS2 loader rejects a required bit its build does not support before world initialization.
- A CLI export preflights its prebuilt ELF before creating or replacing package outputs. The
  loadable ELF section `.p2e_pak` contains three little-endian u32 words: `P2EL` magic, supported
  PAK version and supported module mask. The runtime reads its version and mask from this section.
  Build the ELF from the same project's native scripts.
- `content_hash` is FNV-1a-64 over precisely `total_size` finalized bytes, including padding,
  with bytes 72–79 treated as zero. Offset basis 14695981039346656037, prime 1099511628211,
  and arithmetic modulo 2⁶⁴. Include scene groups and streamed sounds. Compute during cooking.
  The streaming runtime consumes the stored identifier without reading the whole file again.
  This identifies cooked data and excludes native scripts and simulation build identity. The
  network session contract must also account for those when checking compatibility.
- Keep the dense entity arrays, parent-first order and 48-byte `P2eEntity` stride. Append
  two immutable scene sections at the end of the existing section list. The first is a
  `uint64_t` array of nonzero source IDs in dense entity order. The second is a `uint16_t`
  permutation of dense indices ordered by those IDs. These append two entries to the scene
  section table, shifting the fields that follow it in the scene header by 16 bytes.
- Both section counts equal the dense entity count. The runtime rejects a count mismatch,
  an out-of-range index, zero IDs and a sequence that fails strict ascending order. This checks
  uniqueness and full coverage in one pass. Expose bounded ID-to-index and index-to-ID accessors
  on the loaded PAK. Use binary search for ID-to-index. IDs are scoped to a scene asset, so
  a persistent reference pairs its scene asset ID with its entity ID. Include capability and
  identity tests with the retained PAK 5 fixture and a separate PAK 6 oracle.

## Collision query contract (C4)

Implemented in `runtime/common/include/p2e/query.h` (M-010), which states the numeric limits
and tie rules.

Add allocation-free queries for the existing static triangle grid and moving collider boxes.
Expose a geometry mask with separate bits for static triangles and moving boxes. Matching both
preserves the existing default. Content-authored gameplay layers can extend the mask when their
cooked representation is agreed. The legacy raycast and sphere push-out entry points retain
their documented behavior for existing callers.

A ray is a start, direction and nonnegative reach. A segment uses the displacement between
its endpoints. New calls report hit, miss or invalid input. On a hit return the fraction along
the segment, normal and collider type. Moving box hits identify the dense entity and static
hits identify the triangle. Persistent entity references can resolve through C1.

Traverse the grid along the ray in x/z, clipping entry and exit to its bounds. Include points
and segments along cell boundaries and use a deterministic rule for equal-distance hits.
The traversal visits at most a number of cells proportional to the grid width plus height.
Test entry from outside, axis-aligned motion, corners, short segments and hit ordering. Measure
cell visits and candidate tests against the current rectangular scan before integration.

Sphere or vertical capsule movement uses the full displacement for a sweep, including starting
touches and overlaps. Blocking contacts must oppose motion and agree when approaching a thin
wall from either side. The walkable-ground query filters unsuitable normals before choosing
the closest contact. Keep iteration and scratch bounds explicit and preserve a safe position
when the movement solver reaches its work limit.

## Actor input and simulation boundary (C3/C5)

`runtime/common/include/p2e/actors.h` holds up to four actors (`P2E_ACTOR_SLOTS`; M-009,
M-049). `p2e_actors_bind` binds two, 2D or first person; `p2e_actors_add` binds a third and
fourth, first person only, before the first step. The 2D game and its messages stay at two
(`P2E_NETGAME_PLAYERS`). `p2e_actor_move` is one actor's movement and collision for one step,
without sounds, triggers or scripts.

The platform owns wall-clock pacing and maps its devices into the existing logical pad buttons
and axes. An authoritative tick accepts one command per active actor slot for that tick. Commands
carry held inputs, with edge detection derived from the actor's previously accepted held bits.
The tick boundary receives inputs in stable slot order. A missing command is neutral and a
duplicate, stale or unknown-slot command cannot overwrite another actor's input.

The runtime associates an actor with the scene asset ID and authored entity ID, resolving to a
dense entity index when it is bound. Controller state and prior input belong to that actor.
Preserve the existing single-player entry point and the meaning of its script calls, camera,
save hooks and button edges through a scene transition. Preserve the current fixed 1/60-second
single-player step. Snapshot rates and wire quantization remain separate from simulation inputs.

The first multi-actor fixture uses two caller-owned 2D actor slots, the existing controller
configuration, and a repeatable fixed-step trace on the same build. Bind the second actor by
its authored entity ID and rebind the set after world initialization. The primary retains
ownership of existing scripts, triggers, saves and camera. The second actor obeys level
collision and its own input. This keeps PAK 6 authoring and the default world arena intact
while user-facing input configuration and 3D actor binding are developed separately.

## Save schema 2 (C6)

Keep the three slot names, two copies per slot, game directory and stable scene identity.
Read the 288-byte version-1 layout and map its scene identity, sequence and 64 variables
to the new reader's in-memory result. Existing callers keep the save service and scene
fallback behavior. A successful new save writes version 2 to the older or damaged copy
and verifies a complete readback before reporting success.

Use a 32-byte little-endian header for version 2. It holds magic, version, game ID and
sequence as u32, scene asset ID as u64, then payload byte count and CRC-32 as u32. CRC-32
covers the entire file with its checksum field treated as zero. The body consists of
records with u16 type and u16 byte count. Require exactly one variable record (type 1
with 64 little-endian i32 values). Reject inconsistent lengths, duplicate mandatory
records and an unsupported version. Inventory and actor state have later contracts.

Cap the whole save at 512 bytes (C13 raises this to 2048) and use caller reads large enough to detect a trailing
byte. Compare sequence numbers modulo 2³², with deterministic treatment of identical
copies. A recognizable newer-version save must survive an attempted write from this
runtime. Test legacy restore, mixed versions, wrap, readback failure, interruption and
memory-card behavior. Save reads and writes remain bounded and run through the current
platform service. Hardware evidence stays separate.

Rules settled with the implementation (M-011):

- `read` is called with a capacity of 513 bytes (`P2E_SAVE_READ_BYTES`); 2049 since C13.
- Unknown record types are skipped by length and are not written back. A record that must
  survive a re-save needs a new schema version.
- If either copy holds a newer version, saving writes nothing and reports an I/O error.
  Loading uses the other valid copy, or reports a damaged save.
- If either copy cannot be read, saving writes nothing and returns that error.
- A runtime from before schema 2 sees these files as damaged and can overwrite them.

## Fonts and text (C9, implemented)

PAK and blob version become 7. Existing projects are re-cooked; saves are unaffected.

- A new asset type `P2E_ASSET_FONT`. Its blob is a 16-byte header: magic `P2FN`, u32 glyph
  count (1..512), u32 PAK index of its atlas texture asset, u16 line height, u16 reserved
  zero. Then one 16-byte record per glyph, strictly increasing by code point: u32 code point,
  u16 atlas x, u16 atlas y, u8 width, u8 height, s8 x offset, s8 y offset, u8 advance, three
  reserved zero bytes. U+003F must be present and is drawn for a missing or invalid code.
- The atlas is an ordinary indexed texture, at most 256 by 256. The loader rejects a glyph
  rectangle outside it, a zero advance, a bad order, or an index that is not a texture in the
  same scene group.
- `P2eText` gains flag `P2E_TEXT_FONT` (its `texture` field then names a font asset), a float
  wrap width in canvas pixels (0 is none) and a u8 alignment (0 left, 1 center, 2 right).
  Text is UTF-8, `P2E_TEXT_CAPACITY` becomes 128 bytes including the NUL. With the flag clear
  the 16 by 4 bitmap font and its upper-casing behave as before.
- Layout lives in shared runtime code, so desktop and PS2 agree. No kerning or shaping.

## Menus (C10, implemented)

Menus stay ordinary scenes and scripts. No PAK change. The runtime only adds focus.

- `uint32_t p2e_menu_update(P2eWorld *w, uint32_t tag, const uint8_t highlight[4])`, called once
  per step by the menu's script. Items are the enabled entities with `tag`, the first
  `P2E_MENU_ITEMS` (32) in entity order.
- If the world's focus is not one of them, the top-most item takes it, then the left-most, then
  the lowest index. A d-pad press moves to the nearest item in that direction by world position
  (distance along the axis plus twice the distance across it, ties to the lower index). With
  none that way it wraps to the farthest item on the opposite side. One move per step.
- CROSS sends `P2E_EVENT_ACTIVATE` (`p2e_hash("p2e.activate")`) to the focused entity and
  returns it; otherwise the call returns `P2E_NONE`. A press that moved focus this step does not
  also activate.
- A focused entity's text draws in `highlight` instead of its own colour. Nothing else changes
  appearance. `p2e_focused(w)` returns the focus or `P2E_NONE`.
- One focus per world. A scene change or restart clears it. It is not saved. Analog sticks and
  key repeat are not part of this contract.

## Combat core (C11, implemented)

Script-level combat for both slices. No PAK change. Desktop and PS2 share the code.

- **Health.** Two `uint16` per entity in the world arena (counted by `p2e_world_memory`):
  current and maximum. Maximum 0, the initial value, means the entity is not a target.
  `p2e_set_health(w, e, max)` sets both. `p2e_health`, `p2e_health_max` read them.
  `p2e_heal(w, e, amount)` adds up to the maximum and does nothing to the dead.
- **Damage.** `p2e_damage(w, e, amount)` subtracts, stopping at 0, and returns what is left. It
  does nothing to a disabled, dead or non-target entity. It sends `p2e.damaged` (value: the
  health actually removed) to the entity, then `p2e.died` once on reaching 0. The queue is
  bounded, so scripts that must not miss a death also check `p2e_health`. Nothing is despawned.
- `p2e_activate` and `p2e_spawn` refill to the maximum. Scene change and restart clear health.
  It is not saved.
- **Hitscan.** `p2e_hitscan(w, origin, direction, reach, ignore, &shot)` returns a
  `P2eQueryResult` with the limits of C4. It takes the nearest of the static triangles, the
  moving boxes and the trigger boxes of living, enabled targets, skipping entity `ignore`
  (both its boxes). A hit on the moving box of a living target is a hit on that target. On a
  tie a target wins over geometry, then the lower entity index. `shot` holds fraction, point,
  normal and the target entity, or `P2E_NONE` for geometry.
- **Aim.** `p2e_aim(w, origin, direction)` gives the first-person eye and unit look direction,
  and returns 0 in a scene without a first-person player.
- Ammunition and pickups need no engine state: game variables and `P2E_TRIGGER_SCRIPT`
  triggers. Weapons, fire rates and projectiles belong to scripts (M-034).

## Navigation (C12, implemented)

First-person scenes only in this contract. 2D tilemap pathfinding is a later addition.

- **Cooked grid.** PAK and blob version 8. A new scene section holds at most one grid: header
  (x/z origin, cell size, width, height) and per cell a floor height in centimetres (one value
  marks blocked) and an 8-neighbour mask. At most 128 by 128 cells. The cooker starts at 0.5 m
  cells and doubles the size until the level fits.
- A scene asks for a grid with its `navigation` setting (default off, a checkbox in the editor).
  The cooker floods out from the player start over the static collision, using the player's
  radius, height, step height and the movement code's slope limit. One floor per cell: stacked
  floors are not supported and the editor says so when the flood meets one. Moving boxes are
  ignored by the grid.
- The loader checks sizes, that neighbour bits point inside the grid at walkable cells, and that
  heights are finite in range.
- **Search.** Incremental A* with all storage in the world arena, allocated only for scenes with a
  grid and counted by `p2e_world_memory`. At most 8 requests queued, one searched at a time, a
  fixed number of node expansions per step (state the number), a bounded open list and a path of
  at most 64 waypoints. Every limit reports a distinct failure; nothing is dropped silently.
- **Script API** in `p2e/game.h`: request a path between two points, poll it (pending, ready,
  none, limit), read its waypoints, cancel it, and a helper that moves an entity along a path at a
  speed, following the cell floor heights. Despawning the owner cancels its request.
- Same results on desktop and PS2 for the same inputs: integer costs, fixed tie order.

## Game data: items, quests, dialogue (C13, implemented)

**Source.** At most one `data/game.p2data` per project (JSON, stable key order, so it diffs).
It holds items, quests and dialogues. Each has a stable nonzero u64 `id`, unique in the file and
never reused, and a `name` (identifier, at most 31 bytes, unique within its kind) that scripts
pass as `p2e_hash(name)`. A project without the file cooks as before.

| Record | Fields |
|---|---|
| Item | title, description, max count 1..255, slot: none, weapon, armor, accessory |
| Quest | title, 1..8 stages, each a journal text |
| Dialogue | 1..64 nodes |
| Node | speaker, text, up to 2 effects on entry, up to 4 choices, next node or end (used without choices) |
| Choice | text, up to 2 conditions (all must hold), up to 2 effects, next node or end |

Conditions: item count at least n; quest stage equal to or at least n; variable equal to or at
least n. Effects: give n of an item, take n of an item, set a quest stage, set or add to a
variable. Limits: 128 items, 32 quests, 64 dialogues, 512 nodes in all, strings UTF-8 of at most
127 bytes, 32 KiB of string data. The cooker reports an exceeded limit, a duplicate or a
dangling reference as a blocker.

**Cooked.** PAK and blob version 9. A new asset type `P2E_ASSET_DATA`, at most one entry, loaded
with every scene group. The loader checks every count, index, string offset and terminator and
rejects duplicate ids and name hashes.

**State.** In `P2eGame`, so it outlives scenes: a u8 count per item, the equipped item of each of
the three slots and a u8 stage per quest (0 not started, 1..stages, 255 done). The open
conversation (dialogue and node) lives in the world and is not saved. No allocation.

**Save.** Schema 2 has not been released, so it grows rather than becoming 3. New record type 2:
per held item its u64 id, u8 count, u8 equipped flag. New record type 3: per started quest its
u64 id and u8 stage. An id the loaded game lacks is dropped. The cap on a whole save rises from
512 to 2048 bytes. Version-1 and earlier schema-2 saves load with an empty inventory and no
quests.

**Script API** (`p2e/game.h`): item lookup, count, give (returns how many fitted), take (returns
how many were removed), equip, equipped, the nth held item in `{n1}` order; quest stage get and set; start a dialogue for an entity,
ask whether one is open, how many choices are available now, take an available choice, advance a
node without choices, close it. Closing sends `p2e.dialogue_end` to the entity that started it.
A call with an unknown name does nothing and says so in its result.

**Display.** Ordinary Text components gain string tokens, expanded by the shared text code:
`{ds}` speaker, `{dt}` line, `{d1}`..`{d4}` the available choices in order, `{j1}`..`{j4}` the
journal text of the nth active quest, `{n1}`..`{n8}` the title and count of the nth held item.
A token with nothing to show expands to nothing. A cooked font used by a Text with such a token
gets the glyphs of the game data's strings. Choices are picked with the menu focus of C10 on the
choice Text entities; there is no built-in dialogue box.

**Editor.** A game data window to add, edit, reorder and remove items, quests, dialogues, nodes
and choices, with the cooker's complaints shown beside the record, and undo like other edits.

Same results on desktop and PS2 for the same inputs.

## Arena replication (C14, implemented)

Two to four clients play the arena against the dedicated server; bots fill the other sides.
The server alone decides the game. No PAK or save change. The two-actor 2D game and its
messages stay at two players. The PS2 client is C23.

**Feel (M-049).** A client predicts its own actor's movement and looking with
`p2e_actor_move`, from the commands the server has not applied, and reconciles with each
snapshot (`p2e/predict.h`, 64 commands). Other actors and replicated entities are drawn 8 ticks
behind the newest snapshot (`p2e/interpolate.h`). A person's rifle ray (`p2e_actor_hitscan`) is
judged against the boxes as the shooter saw them (`p2e/lagcomp.h`): the server holds the claimed
`view_lag` to what the datagram's ACK allows and rewinds at most 30 ticks. Geometry and boxes
that cannot be shot block both as they were and as they are (`p2e_hitscan_posed`). Every rule
stays the server's.

**Actors.** `p2e_actors_bind` also accepts a first-person scene. The second actor is an authored
root entity named by ID, with a trigger box; binding enables it, and it moves with the primary's
first-person settings and its own state. `p2e_actors_step` drives both from their own inputs.

**Script calls** (`p2e/game.h`): `p2e_actor_count` (1 without an actor set), and per slot the
entity, input, newly pressed buttons, aim and first-person placement. The existing calls keep
meaning slot 0.

**Rules and view.** A behaviour may be marked as a view. Rules behaviours run where the game is
simulated. View behaviours run in single player and on a client, after a snapshot, and may only
read the world and change what is shown or heard: 2D entities, sounds and the camera. `p2e_view_slot`
tells a view behaviour whose eyes it draws for. State a view needs (health, ammunition, weapon,
scores, shot and hit counters) is in variables. The arena is split this way, and its
single-player result line stays the same. A view picks the camera with `p2e_set_camera` and may
change `p2e_scale`, which is not replicated, to hide its own player's body.

**Server.** `netplay_arena_server` is the dedicated server built with the arena's script, host
only. It runs the rules with up to four humans in slots 0 to 3; bots fill the other sides.

**Wire.** Version 2.0, the version byte of every message; a 1.0 HELLO is answered with a 1.0
REJECT. WORLD_SNAPSHOT (kind 8), at 15 Hz and at most `P2E_NET_MAX_BYTES`, carries 1 to 4 actor
entries with the state a client can replay from, variables 0 to 47 and at most 48 entities;
INPUT byte 5 is `view_lag`. The layout is in [the network protocol](NETWORK_PROTOCOL.md). The
arena's projectile mailbox is variables 48 to 63.

The server sends each non-actor 3D entity whose enabled flag, position or rotation differs from
the authored scene. A client puts every other 3D entity back to its authored state, so any
single snapshot is complete and a lost one costs nothing. More than 48 differing entities is
counted and reported, and the lowest indices are sent. Each client is told its slot by WELCOME.

The content fingerprint of this profile is FNV-1a-64 over `MERCURY-FPS-2` (`MERCURY-FPS-1` before
M-055) and the PAK content hash. Input, timing lead, sessions, repeat and neutral rules are those of the two-actor game.

**Seats and handshakes (M-051).** A HELLO reserves a seat until its READY or for 10 s. When
every seat nobody sits in is reserved, a HELLO from a new endpoint is answered with a WELCOME
the server keeps nothing for (the session ID is derived from the endpoint, seat, second and
the run's secret, top bit set); its READY within 10 s takes the seat. REJECT for capacity
therefore means that every seat has a client, or that the endpoint holds a session of another
attempt. The host sets `P2eNetServer.secret` to a value a stranger cannot guess. This is not
authentication.

**Match lifecycle (M-055).** The server owns it: waiting, ready check, countdown, playing,
results, then the next map (`p2e/netmatch.h`; bounded, no allocation, no game rules). WORLD_SNAPSHOT
body bytes 14 to 17 are the match block: byte 14 state (low nibble: 0 waiting, 1 ready check, 2
countdown, 3 playing, 4 results) and seats (high nibble, 1 to 4); byte 15 seated mask (low nibble)
and ready mask (high nibble, a subset of seated, zero outside the ready check); bytes 16 and 17
seconds left, u16 LE. A snapshot with state above 4, seats above 4 or ready not seated is
rejected. Largest datagram 1198 bytes; the header stays 2.0. Ready is an ordinary Start or Cross
held by a seated seat, read from INPUT. A client that receives a snapshot naming another scene of
its PAK leaves its scene and enters that one (`p2e_netarena_client_entered` after
`p2e_world_init`); an unknown scene is counted as mismatched and ignored. Replicated variable 47 is
the arena's mode word (bit 16 hosted, bit 17 playing, bits 0 to 7 score limit).
`P2eNetPlayGame.match` exposes `P2eNetMatchView`. A leave in the countdown stops it; a leave in
play keeps the seat for `rejoin` seconds (3 to 3600, default 15), then frees it and removes the
body. Server settings: a `key=value` file of at most 4096 bytes (`p2e/srvconfig.h`), flags win,
an error names the line; the log is two files of at most half the cap each. The co-op game has
no lifecycle.

**Client.** The desktop client draws the arena with the editor's renderer, from a keyboard or
pad, and has the scripted-input mode of the 2D client.

## Skeletal animation, CPU reference (C15, implemented, M-037)

The EE skins on the CPU into ordinary vertex streams, which the existing VU1 path draws. No VU
skinning yet: this is the reference it will be compared with. Animation events, state machines,
root motion, attachment sockets and bone LOD are not part of this contract.

**Source.** A glTF or GLB mesh with one skin. Its animations that move those joints are its
clips, named as in the file (at most 31 bytes, unique). As glTF says, the skinned node's own
transform is ignored and vertices are in bind space. A file without a skin imports as before.

**Profile limits**, each a cooker blocker that names the asset or entity:

| Limit | Value |
|---|---|
| Joints per skin | 32 |
| Influences per vertex | 2; the two largest of the source are kept and renormalized, and a drop above 0.05 is a warning |
| Clips per skin | 16 |
| Sampled frames per skin, all clips | 1,200 |
| Skinned instances per scene | 16 |
| Skinned vertices per scene, all instances | 12,288 |

Animated scale, levels of detail on a skinned instance and morph targets are refused. A skinned
instance adds nothing to static collision.

**Cooked.** PAK and blob version 10. A new asset type `P2E_ASSET_SKIN` = 9: joints with parents
before children and their inverse bind matrices; per vertex two joint indices and two weights as
u8 summing to 255, in the order of the mesh's vertex stream; per clip a name hash, a frame count
and, sampled at 30 Hz, each joint's rotation (4 x i16) and translation (3 x float); one bounding
sphere over every sampled frame of every clip and the bind pose, with a margin for blends. A new
scene section `P2E_SEC_SKIN` = 24: entity, skin entry, first clip, flags (autoplay, loop), speed.
The loader checks every count, index, weight sum, parent order, offset and size.

**State.** Per instance, in the world arena: clip and time, the clip being blended from and its
time, blend time left and length, speed and flags. It advances by the fixed step, so the same
inputs give the same state. It is not saved. Nothing is allocated at run time.

**Pose.** Between two sampled frames: translation linear, rotation by normalized linear
interpolation on the shorter arc. A blend does the same between the two clips' poses. A looping
clip wraps; another holds its last frame and reports finished.

**Skinning** is shared code in `runtime/common`, so desktop and console compute the same thing. It
runs when an instance is drawn, only for instances that pass the view test against the skin's
sphere. Normals are transformed by the same blended matrices and come out unit length.
`P2eMeshDraw` gains optional position and normal streams that replace the asset's, and their
bounds. A backend must not write a buffer that a DMA chain or VU1 may still be reading, and must
not use a list prebuilt from the asset's own streams for a skinned draw.

**Script API** (`p2e/game.h`): play a clip by `p2e_hash(name)` with a blend time and loop flag;
the current clip; whether a non-looping clip has finished; set the speed. A call for an entity
without a skin or with an unknown clip does nothing and says so in its result.

**Feature.** `skinning` (needs `3d`), module bit and `P2E_FEATURE_SKINNING` as the feature
manifest describes. Without it the console build links no skinning code and reserves nothing.

**Editor.** An entity whose mesh has a skin gets a Skin component: first clip, autoplay, loop and
speed, with undo. Play animates it; the scene view shows the bind pose. Scene and project format
changes follow "Project files and migration".

**Proof.** Host: poses and skinned vertices agree with a reference the test computes from the
source glTF. PCSX2: the console's skinned positions agree with the host's within a stated
tolerance (the FPU is not IEEE), its picture agrees with the editor's, and skinning cost is
measured at about 1,000, 4,000 and 12,288 vertices with 32 joints, blending, with the frame cost.

**As built.** The module bit is 6 (4 and 5 are the save and MMCE capabilities). Baked light on a
skinned instance is refused, since the baked colours would be of the bind pose; a cull distance is
allowed. A uniform static joint scale is folded into the inverse bind matrix; a different scale per
axis, or shear, is refused. A skin is cooked only where an entity has a Skin component. Disabled
entities' clips do not advance, and a blend is at most 10 s. The cooker warns above 6,144 skinned
vertices in a scene.

## Audio mixing and voice priority (C16, implemented, M-038)

Which voice plays what, and how loud, is decided by shared code in `runtime/common` (no heap), so
desktop Play and the PS2 agree. No PAK or save change. Part of the `audio` feature.

**Voices.** One music voice, which effects never take, and 16 effect voices, on both platforms.

**Calls** (`p2e/game.h`). A request has a volume (0 to 1), a pan (-1 left to 1 right) and a
priority (0 to 255, higher matters more). Values outside a range are clamped; a value that is not a
number drops the request.
- `p2e_play_sound` stays: volume 1, pan 0, priority 128.
- A call that also takes volume, pan and priority.
- A call that plays at a position with a range and a priority. In 3D the listener is the camera the
  game view is drawn from: volume falls linearly to 0 at the range and pan follows the camera's
  right axis. In 2D the listener is the centre of the screen. Beyond the range nothing is queued.
  Both are fixed when the sound starts; a playing sound does not follow its source.
- Set the effects volume or the music volume. The platform keeps them across scene changes, and a
  change applies to sounds already playing.

A looping or streamed sound is not an effect: a request for one is ignored.

**Queue.** At most `P2E_MAX_SOUND_EVENTS` (8) requests a frame. When full, a request replaces the
queued one of lowest priority (the latest among equals) if its own priority is higher, and is
dropped otherwise.

**Allocation.** A free voice, the least recently started first. With none free, the busy voice of
lowest priority, the oldest among equals; if its priority is higher than the request's, the request
is dropped. A voice is busy for its sample's length, counted in the fixed steps the platform has
run, so the choice does not depend on reading the hardware.

**Levels.** Left is `min(1, 1 - pan)`, right `min(1, 1 + pan)`, times the request's volume and the
bus volume, times the voice's base level as it is today (effects and music differ). A sound with
default values is as loud as before.

**PS2.** The command to the IOP carries each started voice's volumes, and the voices whose volumes
change without restarting. The IOP sets volumes before key-on. Its status reply gives the volume
registers it reads back from the SPU2.

**Desktop.** Play uses the same allocator and levels, in stereo.

**Not in this contract:** looping effects and handles to stop or change them, music crossfades,
reverb and other effects, sources that move, more buses.

**Proof.** Host tests of the queue, allocation, levels and position. PCSX2: a scripted sequence
gives the host's voice choices, and the SPU2 volume registers read back match the host's levels;
the EE cost of the audio step is measured. That it sounds right needs a person; until someone has
listened, the record says it has not been heard.

As built (M-038): `p2e/mixer.h` is the shared allocator. 3D pan is the camera-right part of the
direction to the source, easing to the centre within one unit; 2D pan is the horizontal offset over
320 pixels. A source at exactly the range is silent. Fixed steps are counted in
`P2eWorld.sound_steps`, and `P2eWorld.sounds` holds `P2eSoundRequest`, so script libraries are
rebuilt.

## Looping effects and music transitions (C17, implemented, M-041)

Extends C16: the same shared mixer, no heap, part of `audio`. No PAK or save change.

**Looping sounds.** A sound asset has an import setting `Loops`, off by default, so existing
projects cook as before. A use of such a sound as an effect cooks a looping copy that stays in sound
memory. It may be at most `P2E_STREAM_SOUND_BYTES` cooked; a larger one fails the cook and names the
asset. Scene music is unaffected by the setting. A Player or Trigger sound field given a looping
sound draws a cooker warning: it will not play.

**Calls** (`p2e/game.h`). A world has at most `P2E_MAX_LOOPS` (8) loops.
- Start a loop with volume, pan and priority, or at a position with a range and priority. Each
  returns a handle, or 0: not a looping sound, all loops in use, or a value that is not a number.
- With a handle: set volume and pan, set the position of a positional loop, set the pitch (0.5 to
  2 times the sound's rate), stop.
- A handle that is 0, stopped or from an earlier scene does nothing. Handles are neither saved nor
  replicated.

A positional loop's levels follow its position and the listener in every frame, by C16's rules.
Beyond its range it is silent and keeps its voice.

**Voices.** Loops use the 16 effect voices. A loop holds its voice until it is stopped or the voice
is taken. A one-shot request takes a loop's voice by C16's rule. A loop takes only a free voice or
one of strictly lower priority, so loops of equal priority do not take turns. A loop without a
voice keeps its handle and starts from the beginning when it can have one; waiting loops are served
by priority, then by age. The effects volume applies to loops.

**Scene changes.** Loading a scene, including a restart, stops every loop.

**Music transitions.** While a scene switch is pending whose scene has different music, the music
fades out over the current scene's **Fade (s)**; the new music fades in over the new scene's. Both
are counted in fixed steps and multiply the music volume. A fade of 0 switches at once, and a scene
with the same music leaves it alone. It is not a crossfade: there is one music voice and one
stream.

**PS2 and desktop.** One command a frame carries the started, stopped, level and pitch changes of at
most 17 voices. Desktop Play makes the same decisions, repeats loops and changes their rate.

**Not in this contract:** crossfades, scripts choosing the music within a scene, handles for
one-shot effects, Doppler, reverb, loop points inside a sound.

**Proof.** Host tests of the handle, voice and fade rules. PCSX2: a scripted sequence gives the
host's voice choices, with the volume and pitch registers read back matching and a loop still
sounding after several of its lengths; the EE cost of the audio step is measured. A person must
listen before the sound counts as verified.

As built (M-041): a positional loop takes a new position but no level, and a plain loop the reverse.
A range of 0 or less returns handle 0. In one step, queued one-shots take voices before waiting
loops. Loops sound through a scene's fade out and stop at the switch. Music also fades in at
start-up. Handles count in `P2eGame.loop_serial`, which is not saved: a handle kept in a saved
variable could match a new loop in a later session.

## Animation events, sockets and root motion (C18, implemented, M-040)

Extends C15. Shared code, part of `skinning`, no heap. PAK and blob version 11; scene format
changes follow "Project files and migration", and old projects cook as before.

**Events.** A Skin component lists at most 8 events: a clip name, a time in seconds and an event
name of at most 31 bytes. An unknown clip or a time outside it fails the cook. When the playing
clip passes the time, the entity's scripts get the event (`name` its `p2e_hash`, `target` the
entity) through the existing queue at the end of that step. A looping clip fires once each time
round; a time of 0 fires when the clip starts; a step that passes one event twice fires it once. A
clip being blended from fires nothing, and neither does backward play. A full queue drops it, as
any event.

**Sockets.** A child of a skinned entity may name a joint of its mesh's skin. Its world transform
is then the parent's, times the joint's current pose in model space, times the child's local
transform. It follows the same clip and blend as the drawn character, in every step, in view or
not. A scene has at most 16 attached entities. The cooker fails on an unknown or ambiguous joint,
a parent without a Skin, or an attached entity that collides or is a player.

**Root motion.** A Skin option, off by default, for the skin's root joint. When on, the joint's
horizontal translation (model X and Z) stays at the clip's first frame in the pose, so the
character stays on its entity, and `p2e_skin_root_motion` gives a script the movement of the last
step in world space. It carries on round a loop and is weighted over a blend. The engine moves
nothing: the script decides, so nothing walks through a wall by itself. Turning and vertical
movement stay in the pose.

**Not in this contract, and why.**
- State machines: gameplay logic is in C scripts, which have the clip, its end and these events. A
  data graph would be a second logic system.
- Bone LOD: posing 32 joints costs about 0.2 ms a character against 1.25 ms of vertices for 1,008
  of them (`docs/BENCHMARKS.md`, emulator figures), so fewer joints would save little. Levels of
  detail for skinned meshes would save more and are a separate matter.

**Proof.** Host tests of each rule against values computed from the source glTF. PCSX2: events
fire in the same steps as on the host, attached entities and root motion agree with the host within
a stated tolerance, and the added cost is measured.

As built (M-040): clip time is a whole number of 1/60000 s ticks, which changes C15: the console
(whose floats round toward zero) and the desktop then reach a time in the same step. A time-0
event is sent on the first step after a clip starts, and nothing is queued in a scene without
scripts. A joint gives an attached entity rotation and position, not scale. Root motion needs
exactly one root joint (the cook fails otherwise), is given in world space, and the call returns 0
with a zero vector without the option. Entities below an attached one cannot have colliders
either. More than 16 attached entities blocks the cook, as the other scene limits do. Editor still
views put attached entities on the bind pose.

## C19 Models with several textures (implemented, M-043)

A glTF model whose materials use more than one base colour image is drawn textured from one
atlas the cooker builds. Cooker, editor and project files only: the runtime, the PS2 code and the
PAK version do not change.

- **When.** The model's triangle primitives use at least two different base colour images, and the
  mesh renderer has no texture chosen. A chosen texture keeps today's behaviour: the model's UVs,
  that texture. Models with one image or none are cooked as before.
- **Atlas.** One cell per image, and one white cell if any primitive has no image. At most
  512x512; if the cells do not fit, all are halved until they do, with a warning naming the sizes.
  Each cell has a border that repeats its edge texels, so filtering does not reach a neighbour.
  Vertex colours keep the base colour factor, as now. The layout depends only on the model file.
- **UVs.** Remapped into the cells at cook time, in a copy of the mesh used by the instances
  that draw the atlas.
- **Format.** The model asset has the texture format setting that textures have, and it applies
  to its atlas. The atlas counts in the GS and PAK budgets like any texture.
- **When it cannot.** UVs outside 0..1 on a textured primitive (tiling), a `Baked` renderer with
  **Tiling (m)**, or an image that cannot be read: a warning says why and the instance is cooked as
  today, without a texture. No project that builds now stops building.
- **Not covered.** Materials that differ in alpha mode or double-sidedness still take the
  renderer's one setting, and the cooker warns. No texture transforms, wrap modes or other maps.

Proof: host tests that cook a model with several textured materials and find each material's
colour at its triangles' UVs; the editor view and PCSX2 show the same picture.

As built (M-043): the 1-texel border is inside each power-of-two cell, so an image is resampled 2
texels smaller each way. If leaving atlases out, largest first, is what lets a project build, that
is done with a warning naming the model; a project blocked anyway keeps them. Levels of detail are
mapped into the main model's atlas, or the instance is drawn without a texture. The atlas has the
model's asset ID in the PAK. In the editor, giving a renderer such a model replaces the built-in
checker with None. Import copies the model's external images beside it, into a folder of its own
on a name clash.

## C20 World sectors (implemented, M-044)

Parts of a 3D scene whose meshes and textures are in memory only near the camera. A new feature,
`sectors`: off, it is not linked and reserves nothing. PAK version 12; other projects cook as
before.

- **Authoring.** A **Sector** component on an entity: a box (half sizes, world axes) centred on
  the entity and an unload margin in metres. The entity and everything below it is the sector's
  content. At most 16 sectors a scene, none inside another, in 3D scenes. A scene setting gives
  the number of resident sectors, 1 to 4, default 2.
- **What streams.** Meshes and textures that only one sector uses form that sector's group in the
  PAK, aligned as scene groups are. Anything the rest of the scene or a second sector uses stays
  in the scene group. Entities, scripts, sounds, static collision and navigation belong to the
  scene and are always present: a sector never takes the floor away.
- **Memory.** Fixed at scene load: one slot per resident sector, each as large as the largest
  sector group, and their textures' GS memory likewise. The cooker fails a scene whose resident
  data, scene group and slots, or GS textures, do not fit, and the budget window shows each part.
  Nothing is allocated later.
- **Unloaded entities** behave as disabled: not drawn, scripts not updated, triggers and moving
  colliders inactive. Their state, transforms and health stay and return with the sector. Stable
  IDs and saves are unchanged.
- **Policy.** A sector is wanted while the camera is in its box, and stays wanted until it is
  outside the box grown by the margin. If more are wanted than there are slots, the nearest
  centres win. A script can pin a sector to load it early. Sectors holding the start view load
  with the scene, before its first frame.
- **Loading.** Later loads never make a frame wait for storage: the console reads in bounded
  parts while frames go on, sharing the device with streamed music. Unloading is immediate. A
  failed read is retried a bounded number of times, then the sector stays unloaded, a line says
  so, the game goes on, and it is tried again after it has stopped being wanted.
- **Scripts.** The sector entity's scripts stay active while it is unloaded and get an event when
  it has loaded and when it is released; calls report a sector's state and pin it. Pins are not
  saved. The desktop loads in the following step, the console when the data has arrived: scripts
  must follow the events, not count steps.
- **Telemetry.** A line per load and release with sector, bytes, microseconds and frames taken.

Proof: host tests of the policy, slot limits, budgets, loader checks and a save round trip; in
PCSX2 a camera path through at least three sectors with two slots, with no late frame caused by
loading, pictures that match the editor once loaded, unchanged memory figures, and a damaged
sector that the game survives.

**As built.** Where the text above was silent:

- Pinned sectors compete with the others by distance, so a pin can lose a slot.
- A disabled sector entity is not wanted. Timers of unloaded content wait; events sent to it are
  dropped; movers and spins go on, as for disabled entities.
- The cooker checks that the slots fit, and so does the console when the scene loads. Opening a
  PAK does not, so one too large for the console still opens on a computer.
- A sectored scene needs a camera and no 2D player; cameras and players cannot be in a sector.
- A scene change or restart reads the sectors again.
- On the console the reader thread runs above the main thread, which is lowered to priority 64.
  While a read is in flight the runtime prints nothing, its profile reports included: a line
  would wait for the read. A script's own `printf` is not held.
- The reader takes the music lock through **a server of its own** (`AUDIO_LOCK_RPC`) with its own
  thread in the sound module. A SIF server holds one pending request whoever sends it, so two EE
  threads must never call one server.
- With two players each world loads for its own camera, so a headless server disables the parts
  of a level far from its own view. Open for the netplay work of P3.

## C21 Particles, sky and decals (implemented, M-045)

The three things specification section 4 lists that the renderer does not have. PAK version 13;
other projects cook the same content as before.

### Particles

A new feature, `particles` (module bit 8), for 2D and 3D. Off, it is not linked and reserves
nothing.

- **Authoring.** A **Particle emitter** component: texture (none is plain white), maximum
  particles (1 to 256), rate per second (0: only bursts), burst at start, lifetime and speed each
  with a variation, spread angle around the entity's up direction, gravity, size and colour
  with alpha at birth and at death, alpha or additive blending, and whether it emits at start.
- **Space.** Particles keep their own positions once born: world metres in 3D, canvas pixels in
  2D (+y down, as 2D entities).
- **Limits.** At most 16 emitters and 512 particles a scene, counted from the maxima. Memory is
  fixed at scene load; the cooker fails a scene over the limits. A full emitter gives no birth.
- **Simulation.** In the fixed step, with a seeded generator per emitter: the same inputs give
  the same particles on a computer and on the console. No collision. Not saved, not replicated.
- **Drawing.** Squares facing the camera, fogged, with the blended materials, not sorted within
  an emitter. No allocation per frame.
- **Lifetime of the emitter.** A disabled or unloaded emitter has no particles; enabling it
  starts it over. Emitter textures stay with the scene, also inside a sector.
- **Scripts.** Emit a number now, turn emission on or off, and count the living particles.
- **Budget.** The cooker reports emitters and particles. No cost warning: in PCSX2 no load
  within the limit cost 2 ms of a frame (D-031).

### Sky

Part of 3D; no feature of its own.

- A scene setting **Sky**: a panorama texture mapped on a sphere around the camera
  (equirectangular: width covers 360 degrees, height from straight up to straight down), with a
  tint. None by default: the clear colour, as now.
- Drawn before everything else, turning with the view and never moving with it; not lit, not
  fogged, writing no depth, so it never hides anything at any distance.
- Its texture counts in the GS budget like any other.

### Decals

No new drawing path: a decal is a flat quad with alpha or additive blending.

- A built-in **Quad** mesh, so a decal needs no model.
- A script call that puts an entity on a surface: at a point, its front facing a normal, lifted
  off by a small distance. With `p2e_hitscan` and a pool of disabled entities this makes marks
  where shots land.
- Not done: projection onto geometry, clipping at edges, or a decal system of its own.

Proof: host tests of the generator, limits, loader and cooker checks and the placement call, and
undo and saving in the editor; in PCSX2 a scene with a sky, alpha and additive emitters at the
particle limit and a placed decal, whose picture matches the editor, with the frame time of the
particles measured and unchanged memory figures.

As built: the script calls are `p2e_emit`, `p2e_emission`, `p2e_particle_count` and
`p2e_place_on_surface(w, entity, point, normal, lift)`. PAK 13 adds the sections `P2E_SEC_EMITTER`
and `P2E_SEC_SKY`. Spread is the largest angle from up; positive gravity pulls down. Canvas
particles lie over the world and under the HUD, and the editor's Scene view does not draw them.
Random numbers, ages, birth counts and colours are integers; positions and velocities are floats
and may differ in the last bits between console and computer.

## C22 Arcade vehicles and tracks (implemented, M-046)

The base of the racing slice (specification sections 6 and 12). A new feature, `vehicles`
(module bit 9, needs `3d`): off, it is not linked and reserves nothing. PAK version 14; other
projects cook the same content as before.

### Vehicle

- A **Vehicle** component on a 3D entity; the entity's mesh and children are the car's body.
  Tuning: top speed, reverse speed, acceleration, braking, coasting drag, steering rate and how
  much of it is left at top speed, grip (how fast sideways speed dies), handbrake grip, collision
  radius, ride height. At most 8 vehicles a scene.
- Driven by one of: the pad (cross accelerates, square brakes and reverses, left stick or D-pad
  steers, circle is the handbrake), a computer driver, or a script
  (`throttle`, `brake`, `steer` in -1..1 and the handbrake). Scripts can take control away and
  give it back, for a countdown.
- Kinematic and arcade: one sphere against the static triangles and the moving boxes, with the
  C4 queries. It stays on the ground and tilts with it, falls under gravity off a ledge, slides
  along walls losing speed, and never passes through a wall at any speed the tuning allows.
  Vehicles push each other apart and exchange speed along the line between them. No rigid-body
  solver, no suspension, no tyre model.
- Fixed 1/60 s step, no allocation. The state of a vehicle is one plain struct that a later
  snapshot can carry (position, velocity, heading, controls, race progress). It is not saved.

### Track

- A **Track point** component: its number along the lap, a half width, and whether it is a
  checkpoint. Point 0 is the start and finish line and is always a checkpoint. At most 128 points
  and 32 checkpoints a scene; the cooker refuses gaps and repeats in the numbering.
- A checkpoint is a gate across the direction of the track at its point. It is crossed by the
  movement of a step, so speed cannot skip it, and only forwards counts.
- Race: the number of laps is a scene setting. A lap counts when every checkpoint was crossed in
  order and then point 0; a missed checkpoint means no lap. The engine keeps each vehicle's lap,
  next checkpoint, lap time, best lap and finishing time in steps, and its position in the race.
- Computer driver: steers along the track points with a skill setting that scales its speed,
  slows for sharp turns, and recovers when stuck by reversing and, after a longer time, being put
  back on the track. The same inputs give the same race on the same build.
- Scripts: read lap, checkpoint, times, position and wrong way; events for a checkpoint, a lap
  and a finish.

### Chase camera

- A **Chase camera** component on a camera entity: the entity it follows, distance, height and
  how stiffly it follows. It comes closer rather than pass through a wall.

Proof: host tests of the driving rules, walls at top speed, slopes, contact between vehicles,
checkpoint order, shortcuts and backwards driving, a computer driver finishing laps, the loader
and cooker checks, and undo and saving in the editor. In PCSX2 a computer-driven race on a test
track: the same finishing order and lap counts as the desktop, lap times compared, pictures
against the editor, no late frame, the measured cost of 8 vehicles and unchanged memory figures.

As built: the script calls are `p2e_vehicle` (the whole state), `p2e_vehicle_drive`,
`p2e_vehicle_control`, `p2e_vehicle_speed`, `p2e_race_laps` and `p2e_race_checkpoints`; the events
are `P2E_EVENT_CHECKPOINT`, `P2E_EVENT_LAP` and `P2E_EVENT_FINISH`. PAK 14 adds the sections
`P2E_SEC_VEHICLE`, `P2E_SEC_TRACK_POINT` and `P2E_SEC_CHASE_CAMERA` and the scene's lap count.
A track needs 3 points and 2 checkpoints; gates reach 4 m above and below their point. Brake wins
over throttle. A car 50 m below where it was authored is put back. At most one vehicle is the
pad's. What holds a vehicle may not turn, scale or move, and a vehicle carries no colliders. A
vehicle in an unloaded or disabled sector stands still. The computer driver does not avoid
obstacles. A chase camera has no parent. See D-032.

## C23 PS2 network client (implemented, M-048)

**Feature.** `network` (bit 10) in the project's list; needs no other feature (M-050; M-048 needed
`3d`); not in `kDefaultFeatures`,
so new and older projects lack it. Not a PAK module: `P2E_MODULE_*`, the ELF marker and the
cooked PAK are the same either way. Staging states `P2E_FEATURE_NETWORK` 0 or 1 and only with
1 adds `ps2/net/*.c`, `net/src/{codec,window,session,netgame,netparty,netplay,netconfig}.c`
(and with `3d` also `netarena,predict,interpolate,lagcomp`),
`net/include`, libraries `ps2ip, netman` and modules `dev9, netman, smap`.

**Settings.** `NETWORK.CFG` beside `GAME.PAK`, at most 1,024 bytes, `key=value` with `server`
(required), `port`, `ip` (`dhcp` or fixed), `netmask`, `gateway`, `actor`, `actor3`, `actor4`; `p2e/netconfig.h`
parses it and any unknown, repeated or bad entry refuses the file.

**Client.** A build with the feature is a client of one game: the arena when the startup scene
has first-person players (two to four), and otherwise the party game (C24). It has no offline
play. `p2e/netplay.h` holds the states and messages over `p2e/session.h` and a game's client
(`P2eNetPlayGame`, from `p2e/netarena.h` or `p2e/netparty.h`): no sockets, clocks or allocation. The caller reports
adapter, link and address and supplies open, close, send and nonblocking receive. On PS2 the
main thread alone calls it, at priority 96 so that lwIP's and NetMan's threads run;
`network_tick` replaces `p2e_world_update` and only views run; the party client follows the
server's scene changes and the arena client does not.
At most 64 datagrams are taken a frame.

**Session.** Wire 2.0 (C14). A client with no command to send sends ACK_ONLY once a
second; every new attempt uses a new source port and nonce.

## C24 Network party game (implemented, M-050)

Two players of a 2D top-down game on a dedicated server (`p2e/netparty.h`, wire kind 9
`PARTY_SNAPSHOT`, version 2.0, fingerprint FNV-1a-64 of `MERCURY-PARTY-1` and the PAK content
hash). The server alone runs rules behaviours; a client sends INPUT, runs only `.view`
behaviours and predicts nothing. Each snapshot is complete state, so a lost one costs nothing:
variables 0 to 31, items, quest stages, equipment, dialogue and node, menu focus, a fade level,
enabled bits, up to 48 moved entities and the four newest sounds, numbered. A scene has at most
512 entities, and every scene with a 2D player has a second one with the ID `52b0000000000002`,
disabled as authored.

**Party variables.** `var[31]` (`P2E_PARTY_VAR`) is 0 in single player, else 4 plus a bit for
each seat taken. `var[30]` (`P2E_PARTY_LEAD_VAR`) is who holds the menu, talk or turn. Rules
branch on these; single player behaves as before.

**Seats.** A seat silent for 5 s is free and its body leaves the level; whoever joins next takes
it and the whole state. With nobody seated no tick passes. Nothing is saved. The 5 s is for a
seated client; a reservation by HELLO is as in C14.

**Runtime calls.** `p2e_actor_menu_update`, `p2e_actor_inside` and `P2eWorld.follow` (the
entity a 2D client's camera follows, plus one). Layout and message details are in
`docs/NETWORK_PROTOCOL.md`, game rules in `docs/MULTIPLAYER.md`. See D-036.

## C25 Network racing (implemented, M-056)

The racing template's *Sunspur Circuit* with one to four people and up to three computer cars on
a dedicated server (`p2e/netrace.h`, `netplay_racing_server`), under the match lifecycle of C14
(M-055).

- **Wire.** RACE_SNAPSHOT is packet kind 10; the header stays 2.0 (as PARTY_SNAPSHOT, kind 9). Body: an
  18-byte prefix (tick, scene, cars, laps, lifecycle state and seats, seated and ready masks,
  seconds left) and 48 bytes per car (position, velocity, heading, the ground it tilts with, laps,
  next checkpoint, place, flags, serial); four cars are 238 bytes. 15 Hz. Layout and golden bytes are
  in `docs/NETWORK_PROTOCOL.md`. The fingerprint is FNV-1a-64 over `MERCURY-RACE-1` and the PAK
  content hash: an arena, party or other peer is refused at the handshake.
- **Authority.** The server alone decides positions, checkpoints, laps, order, finish and results,
  on the engine's vehicle step (C22, unchanged) at a fixed 1/60 s. Clients send only controls through
  INPUT (throttle, brake, steer, handbrake). Each snapshot holds everything a client shows, so a lost
  one costs nothing.
- **Client.** A client predicts its own car from the commands the server has not yet applied, with the
  same step, and reconciles; other cars are drawn between snapshots. A replay is bounded; on the
  PS2 client in PCSX2 the worst replay frame was about 0.5 ms (13 steps), against a budget of 8 ms.
- **Runtime calls** added in `runtime/common` without changing the vehicle step:
  `p2e_vehicle_restore`, `_advance`, `_pose`, `_computer`, `_follow`, `_autodrive`, and the
  internal `p2e_race_locate` and `p2e_race_follow`.
- **Settings.** The server's `ai` (computer cars, 0 to 3) and `grace` (seconds the others have after
  the first finish) join the M-055 keys; everything else of the lifecycle is as C14.
- **Staging.** A project whose startup scene is a networked race (`scenes/online.p2scene`, reached
  by a disabled far-away link in the single-player race scene) is built as the race's client
  (`P2E_NET_RACE=1`); otherwise as before.

Checked in PCSX2 and with scripted clients only: no person has played a race over a network, and
nothing has run on a console. See D-040.

## Save schema 3: entity, script and pool snapshots (C26, implemented, M-064)

Schema 3 keeps the schema-2 header, the two-copy alternating write, readback verification and the
newer-version-survives rule. After the existing records (little-endian):

- type 4, authored entity snapshots, 52 bytes each: stable entity ID, position, quaternion, two motion
  scalars, health and maximum, flags;
- type 5, script state, 80 bytes: entity ID, behaviour hash, authored layout version, 64 state bytes;
- type 6, active tagged pool slots, 56 bytes: the type 4 layout plus a tag hash.

The scene ID is in the header. Limits 64, 32 and 32 records; over capacity gives an explicit
`P2E_EVENT_SAVED` failure and nothing is written. A state record whose layout version or behaviour
hash differs is rejected, not restored. Schema 1 and 2 saves load unchanged (schema 2 still skips
unknown records and keeps its 2,048-byte rule); schema 3 rejects unknown or inconsistent records. Cap
9,600 bytes (10 clusters per maximum copy). Handles are never saved. The opt-in flags are PAK 14 entity
flag bits (no PAK version bump); a project that sets none writes the same records as before.

Checked in the host tests (54/54, ASan on the core tests) and one targeted PCSX2 cold-restart run
(492-byte copy, entities restored, first write 468.8 ms in the emulator); that run was not repeated
after the last fixture edit. Not run on a console. See R-085.

## Runtime UI bindings, panel visibility, input control and Save schema 4 (C27, implemented, M-067)

- **Runtime UI (`P2eUi`, world arena, transient, zero heap):** fixed capacity `P2E_UI_BINDINGS = 64`
  (`P2E_UI_TEXT_BYTES = 64` bytes including NUL), `P2E_UI_BARS = 16`, `P2E_UI_FOCUS_SLOTS = 8`.
  Setters (`p2e_ui_set_int`, `_float`, `_text`, `_progress` and `*_id` variants) short-circuit on
  unchanged values and format once on write; `{ui:<key>}` tokens expand in `render.c` without
  per-frame formatting, and `cook.cpp` harvests ASCII `32..126` for TrueType texts using `{ui:...}`.
  `p2e_ui_bind_bar` / `p2e_ui_set_bar` scale a sprite horizontally from its authored left edge and
  skip zero-area draws. No PAK format version change (`P2E_FORMAT_VERSION` stays `14`).
- **Non-destructive visibility & player control:** `p2e_set_visible` / `p2e_ui_set_panel_visible`
  toggle `P2E_ENTITY_ENABLED` without resetting child flags, transforms, or script state and without
  calling `destroy`. `p2e_set_player_control(w, 0)` pauses 2D/FPS player update and triggers while
  keeping the player entity and camera rendering live; desktop Play routes Arrow/WASD to D-pad edges
  in FPS scenes when `player_control == 0`. `p2e_set_focus` and `p2e_ui_menu_update` add explicit
  and per-tag focus restoration, focused sprites tint with `menu_highlight`, and multi-column menu
  wraps preserve the closest column/row.
- **Persistent variables (`P2E_VARS = 256`) and Save schema 4:** expands `P2eGame::var` from 64 to
  256 `int32_t` slots (`{v0}`..`{v255}` in `text_token.h`). Legacy `P2eSaveFile` stays pinned at
  `P2E_SAVE_V1_VARS = 64` (288 bytes). Schema 4 (`P2E_SAVE_MAX_BYTES = 10368`, 11 clusters max)
  trims trailing zero variables above 64 (`256..1024` bytes for record type 1) so projects using
  only `v0..v63` keep 292-byte bare saves (1 cluster). Schema 1, 2 and 3 saves load and zero-extend
  `var[64..255]`; older schema-3 runtimes refuse to overwrite schema-4 saves (C6). Network wire
  replication subsets (`P2E_NET_WORLD_VARS = 48`, `P2E_NET_PARTY_VARS = 32`) are unchanged.

## Runtime UI capacity expansion and lifecycle management (C28, implemented, M-069)

- **Expanded transient capacities (`p2e/runtime.h`, compile-time `#ifndef` overridable):**
  `P2E_UI_BINDINGS = 256` (was 64), `P2E_UI_BARS = 32` (was 16), `P2E_UI_FOCUS_SLOTS = 16` (was 8),
  `P2E_UI_TEXT_BYTES = 64` (unchanged). `P2E_VARS = 256` and `P2E_SCRIPT_STATE_BYTES = 64` are
  strictly unchanged, and `sizeof(P2eGame)`, `sizeof(P2eWorld)`, `p2e_script_abi()`, PAK 14, and
  Save Schema 4 are unchanged.
- **Memory footprint and O(1) lookup (`runtime/common/src/ui.c`):** `p2e_ui_memory()` is `23,968`
  bytes (`23.41 KiB`, `+18,384` bytes / `+17.95 KiB` over v0.6.2's `5,584` bytes; `3.51%` of the
  `512 KiB` scene arena, zero heap allocation). Bindings use a fixed 512-slot power-of-two
  open-addressing hash index table (`<= 50%` load factor) with backward-shift deletion (zero
  tombstones) and an O(1) free-slot stack; progress bars and focus slots stay densely packed for
  minimal iteration cost.
- **Lifecycle APIs (`p2e/game.h`):** `p2e_ui_remove_binding` / `p2e_ui_remove_binding_id`,
  `p2e_ui_set_group` / `p2e_ui_set_group_id`, `p2e_ui_clear_group` / `p2e_ui_clear_group_id`,
  `p2e_ui_has_binding` / `p2e_ui_has_binding_id`, `p2e_ui_binding_count`, `p2e_ui_unbind_bar`, and
  `p2e_ui_clear_focus`. String-keyed setters automatically derive a dot-prefix group hash when no
  explicit active group is set. Scene loads reset `P2eUi` cleanly via `p2e_world_init` while
  preserving `P2eGame::var`.
