> Report of audit A-01 by an agent worker at commit ef0d3f1. It is evidence to check, not a tested
> result.

# A-01: architecture, editor, cooker, gameplay audit

Base `ef0d3f1` (verified with `git log`, clean tree). Read-only: nothing built, run or installed, so
every statement is from source. Test results quoted in DEVELOPMENT_STATUS.md were **not** reproduced.
Paths: `rc/` = `runtime/common/`, `cook/` = `tools/asset_cooker/`. `runtime/desktop/` does not exist
(INTERFACE_CONTRACTS.md:15 still lists it). PS2 code is cited only where section 3 needs it (A-02 owns it).

## 1. Implemented versus spec

### §3 Architecture and feature profiles
| Item | State | Evidence |
|---|---|---|
| editor / cooker / runtime / renderer separated | partial | `P2eRenderer` table rc/include/p2e/runtime.h:213; CMakeLists.txt:45-86; editor/CMakeLists.txt:45. Simulation, 2D controller and draw share rc/src/world.c |
| platform abstraction | partial | storage table (save.h:42) and renderer only; input, audio, loop policy duplicated per platform (§2) |
| network transport | absent | no sources |
| versioned interfaces | partial | one PAK version for everything (format.h:16); no version on the script API |
| feature manifests / dependency resolution | absent | §4 |
| stable entity/component IDs | partial | editor has 64-bit IDs (cook/project.hpp:176); cooked scene has indices only (format.h:225-231), ID map stays host side (cook/cook.hpp:22) |
| deterministic serialization | partial | cook is deterministic (tests/unit/test_core.cpp:1591); simulation determinism untested; no world-state serialization |
| no host pointers on disk | implemented | offsets only; save.h:32-38 is flat |
| bounded pools / allocation-free runtime | implemented | arena only (world.c:31-37, 174-238); no malloc in rc/ |
| stable handles with generations | absent | entity = index; spawn reuses slots (gameplay.c:162-171) |

### §5 World and assets
| Item | State | Evidence |
|---|---|---|
| prefabs | partial | editor-side copies only (cook/prefab.cpp); cooked scene has none |
| scene switching, per-scene groups | implemented | format.h:64-68; pak.c:508-532 |
| additive sectors, streaming chunks, async, residency, persistent IDs | absent | unit of load is a whole scene; only music streams (format.h:71) |
| checksums, dependency tables, manifest in packages | absent | P2ePakHeader has no checksum or content hash (format.h:73-79) |
| PNG/WAV/OBJ/glTF/GLB | implemented (subset) | cook/mesh.cpp; docs/ASSET_PIPELINE.md:8-15; glTF merged to one mesh, one texture |
| compression, animation quantization | absent | palettes only (cook/palette.cpp) |

### §6 Physics and collision
| Item | State | Evidence |
|---|---|---|
| ray query, sphere push-out | implemented | collision.c:175-195, 246-299 |
| segment/overlap/sphere or capsule sweeps, layers, broadphase for movers | absent | colliders are a linear list (collision.c:190) |
| triggers | partial | player-only (world.c:442-488); entity-entity only by script polling (gameplay.c:212-230) |
| character: slopes, steps, grounding | implemented | fps.c:48-148 (two spheres) |
| moving platforms, camera collision | absent | ground test does not carry the rider (fps.c:76-94) |
| rigid bodies, CCD | absent | 2D/FPS controllers sub-step, max 32 (world.c:327, fps.c:137) |

### §7 Gameplay
Implemented: C99 behaviours, events, timers, pools, keyframes, 64 int variables, saves, four trigger kinds
(game.h; gameplay.c). Absent: action maps, remapping (scripts read pad bits, runtime.h:18-30), second
controller (`P2eWorld.input` is one, runtime.h:165), vibration, and every actor/health/inventory/quest/
dialogue/weapon/vehicle/combat system. One player per scene, enforced at pak.c:234 and cook.cpp:617.

### §8 AI and navigation
Absent entirely. Only building blocks: raycast, tags, timers.

### §9 UI, audio, persistence, scripting
| Item | State | Evidence |
|---|---|---|
| UI canvas/layout/focus/menus | absent | sprites plus 31-char ASCII text with `{c}{t}{vN}` (world.c:712-757; format.h:28, 405-414) |
| audio | partial | one-shot and looping music; no volume/pan/bus/priority/spatial. 16 PS2 effect voices (audio_rpc.h:13) vs 8 desktop (editor/app/play.hpp:44): parity gap |
| saves | partial | CRC, two files, read-back (save.c). Vars + scene only; a version or var_count mismatch reads as corrupt, no migration path (save.c:28-32) |
| scripting | partial | game.h; no version, no query API (raycast is in runtime.h), no gameplay/net handles; TinyCC host, gcc PS2 |

### §11 Editor
Implemented: hierarchy, inspector, gizmos, tilemap painting, undo (200 JSON snapshots, document.cpp:10),
autosave, prefabs, templates (4 generators plus empty, editor.hpp:92), budget panel, Build/Run, folder/ISO
export, extensions, themes. Absent: feature profiles, animation timeline/state machine, navigation,
item/quest/dialogue, weapon/vehicle, UI layout, input mapping, replication/server tools, multi-client
playtest, script debugger, asset rename/delete/thumbnails, multi-select.

### Docs that disagree with the code
- format.h:1 says "version 4"; line 16 is 5. INTERFACE_CONTRACTS.md:216 says "PAK version stays 3".
- INTERFACE_CONTRACTS.md:74 "nothing else is dropped silently": blended meshes past 64 are drawn unsorted
  with no counter (world.c:9, 850-851); sounds past 8 are dropped (gameplay.c:321-323).
- INTERFACE_CONTRACTS.md:175-176 still describes the ps2.yaml template as pending.
- EDITOR_ARCHITECTURE.md:20-21 "no native gameplay code yet": scripts load into the editor process (scripts.hpp).
- EDITOR_ARCHITECTURE.md:63 lists "project templates" as missing; they exist.

## 2. Module boundaries and coupling

Direction today: `editor -> p2e_document -> p2e_cooker -> p2e_runtime`; PS2 compiles rc/ from staged
copies (editor/app/build.cpp:105-119). No upward or platform includes in rc/ (only libc/libm), and no mutable
globals there. Coupling the spec wants separated:

1. **Cooked layout is the runtime's in-memory layout.** pak.c and world.c cast blob bytes to structs
   (little-endian, native floats). Any field change is a format bump, and every blob header must equal
   `P2E_FORMAT_VERSION` (pak.c:64, 91, 115, 152, 170, 227, 425): no per-asset-type versioning.
2. **`P2eWorld` is a public struct** (runtime.h:134-181) holding host pointers, simulation state, 2D camera,
   editor overrides (`view_override`, `screen_origin`) and culling caches. Snapshot/replication/save of world
   state has no boundary to use. Samples do not read its fields, so hiding them is still affordable.
3. **world.c mixes** transforms, 2D controller, triggers, camera, culling, 2D batching and text layout.
4. **Singular player/input** across format (sections PLAYER/FPS_PLAYER), world (runtime.h:149) and script API
   (`p2e_player`, `p2e_input`, `p2e_hurt_player`).
5. **Host project model lives in the cooker** (cook/project.hpp: documents, prefabs, templates, budgets); the
   library also holds benchmark, telemetry and packaging (CMakeLists.txt:60-75). A server export or manifest
   resolver will land in this same library unless split.
6. **Platform policy duplicated:** fixed step and catch-up (editor/viewport/viewport.cpp:386-398 clamps;
   runtime/ps2/ee/main.c:168-171 drops and counts), stick dead zone (play.cpp:11-18 vs main.c:76-82).
   No render interpolation on either (spec §2).
7. Scripts compile into editor and ELF only; a server needs the same step (editor/app/compiler.cpp is
   editor-private).

## 3. Versioned formats and APIs

| Format / API | Version now | Notes for migration |
|---|---|---|
| GAME.PAK and all blobs | 5 (format.h:16) | 64-byte header has **no spare field** (static assert :417). Spares: `P2ePakEntry.reserved`, `P2eSceneHeader.reserved` (:217, not checked), MeshHeader reserved[3]. New scene section changes the 224-byte header |
| project.p2proj | 2 (project.hpp:232) | unknown keys ignored on load and **dropped on save** (project.cpp:576-587): a `features` key requires version 3 |
| .p2scene / .p2prefab | 1 (project.cpp `kVersion`) | unknown components/keys ignored on load and lost on save (sceneFromJson, project.cpp:468+). Adding components without raising it loses data in older editors |
| asset .meta | none | `{id, format}` |
| save file | 1 (save.h:18) | fixed 288 bytes; no migration |
| extension.json | api 1 (extensions.hpp:14) | exact match required |
| telemetry lines | `v=1` | INTERFACE_CONTRACTS.md:234 |
| script C API (game.h) | **none** | P2E_REGISTER exports table + count; `P2eBehaviour`/`P2eScript` layout is ABI (game.h:22-43) |
| renderer / storage tables | none | runtime.h:213, save.h:42 |
| event/tag/behaviour names | FNV-1a 32 (format.h:48) | no collision check seen in the cooker for tags/events |
| network protocol | does not exist | |

Migration today: `.p2proj` 1->2 only, editor only, with backup (project.cpp:589-598). No scene, save or PAK
migrators (PAK is recooked).

## 4. What a feature manifest must touch

- **Declare:** `Project` (project.hpp:234-258), load/save (project.cpp:576, 713-744, version 3), templates,
  editor project UI (editor.cpp:253-276), `p2cook new`.
- **Resolve:** a new host resolver (dependencies, e.g. networking needs none of 2D) used by cook and build. The
  cooker must *reject* components belonging to a disabled module (checks live in cook.cpp:442-663).
- **Cooked:** the runtime needs a required-module mask so a build lacking a module refuses the PAK. No header
  space: format 6.
- **Runtime:** all sections always exist (22 `P2eSection`s; disabled ones cost 8 bytes of header). World arena
  is already per-content (world.c:31-37). Fixed costs are inside `P2eWorld` (32 events, 32 timers, 8 sounds).
- **PS2 build (where unused pools are reserved):** staged.yaml compiles `ps2/ee/*.c, common/src/*.c` and
  embeds all 12 IRX unconditionally; static buffers: PAK 9 MiB (loader.c:16), arena 512 KiB (main.c:20),
  VU chains 2x64 KiB (vu.c:11), mesh lists 64 KiB (mesh.c:52), GIF packet 64 KiB (renderer.c:32), heap 512 KiB,
  IOP stream 8x8 KiB (audio_rpc.h:17-19). `audio_init` and `card_init` are always called (main.c:137, 144).
  So BuildManager must generate the yaml/defines from the manifest (build.cpp:105-112 copies it verbatim).
  Only `P2E_PROFILE` and `P2E_MMCE` switches exist.
- **Budgets:** `eeLayout` hard-codes the capacities (cook/budget.cpp:307-324) and `BudgetProfile` is a second,
  unrelated "profile" concept (targets only). Name the two apart.
- **Desktop:** preview links everything; parity means the cooker's rejection, not a second build.
- **Export:** package.cpp must include only the licenses of linked modules.

## 5. Headless server and codec

**Reusable as is:** all of rc/ is C99 with libc/libm only. `p2e_pak_open` + `p2e_world_memory` +
`p2e_world_init` + `p2e_world_bind` + `p2e_world_update` run without graphics, audio or pad: rendering is only
reached through `p2e_world_draw`, sounds are a queue to discard, input is a plain struct, storage may be NULL.
`p2e_cooker`/`p2cook` can produce the PAK. `P2E_STATIC_ASSERT`, `p2e_hash` and the finite-float check pattern
(pak.c:39-47) are useful.

**Not reusable for a codec:** there is no endian-explicit reader/writer anywhere; CRC-32 is `static` in
save.c:7-16; `P2eInput` is five native-endian fields with floats; no tick counter (only float `time`).

**Blocks an authoritative server:**
1. One player, one input, one camera per world (§2.4). This is the main structural block.
2. No stable network identity: indices only; no content hash to prove both ends hold the same PAK.
3. No state capture/restore: state is spread over entities, activated, scripts, animations, clips, timers,
   events, player, game vars, `previous_buttons`. Client prediction needs a second world or partial rewind.
4. 2D player movement, camera and animation clip selection are interleaved in world.c; movement is not
   callable for one actor with one input (`update_player`/`p2e_fps_update` take the world's single player).
5. Scripts must be compiled into the server per project; no headless build path exists.
6. A server still needs mesh blobs (bounds, world.c:115-157) and loads textures/sounds it never uses.
7. Float math via `sinf/cosf/atan2f`; EE and host will diverge. Plan on corrections, not lockstep.

## 6. Capacities and hot paths

| Limit | Value | Where |
|---|---|---|
| assets / PAK; entities and each section / scene | 1024; 2048 (draw 6144) | format.h:20-21; pak.c:230 |
| mesh vertices; VU batch; texture | 65535; 72; 512^2 | format.h:22-24 |
| tilemaps; side; tiles | 8; 256; 1023 | format.h:25-27 |
| static tris; grid; indices; moving colliders | 16384; 128x128; 131072; 64 | format.h:38-41 |
| scripts; anims; keys; clusters | 256; 128; 2048; 256 | format.h:42-44, 270 |
| events; timers; vars; script state | 32; 32; 64 int32; 64 B | runtime.h:103-112; game.h:19 |
| sound events/frame; quads/draw; blended sorted | 8; 64; 64 | runtime.h:15-16; world.c:9 |
| GS textures; SPU samples; resident+group; file; arena | 1296 KiB; 1536 KiB; 9 MiB; 256 MiB; 512 KiB | format.h:30-36, 70 |
| text; title; save slots | 31 chars; 31; 3 | format.h:28,45; save.h:16 |

By calculation (not measured), 2048 entities with 2048 meshes and 256 scripts need roughly 440 KiB of arena:
new per-entity components have little headroom.

Runtime per-step/frame work (no heap allocation):
- `p2e_update_transforms` walks all entities up to **5 times per step** (world.c:537, 542, 544 and 548), with a
  48-byte compare each: up to 4 steps x 5 x 2048 in a catch-up frame.
- Every trigger tested every step (world.c:462); each scripted one scans all scripts (gameplay.c:417-427):
  O(triggers x scripts), worst about 2048 x 256.
- Events: O(32 x 256) (gameplay.c:457-464). `p2e_find`, `p2e_has_tag`, `trigger_of` are linear;
  `p2e_touching` is O(tags x (tags + triggers)); `p2e_spawn` repeats `p2e_find`.
- Raycast visits every cell in the ray's XZ **bounding box**, no DDA, no de-duplication of triangles
  (collision.c:255-271): a long diagonal can cover all 16384 cells. Must change before hitscan or AI sight.
- Drawing: all clusters then instances; insertion sort capped at 64.
- KNOWN_ISSUES records 1500 moving cubes = 5.8 ms (PCSX2, not hardware).

Editor: full recook on the UI thread on every document revision, with PAK and arena reallocation
(editor.cpp:537-560); hierarchy copies the whole entity vector every frame (editor.cpp:372); undo stores a
whole-scene JSON string per step; `Scene::find` is linear.

## 7. Test gaps that matter

Present: one 1667-line runner (tests/unit/test_core.cpp) with cook/load, seeded PAK corruption, 2D, FPS, glTF,
scripts/saves, prefabs, scale, streaming, indexed textures, budgets, telemetry; document, ui, compiler tests;
CI (.github/workflows/ci.yml). Not run here.
Missing:
1. No golden PAK / golden project fixtures: a format or project bump cannot be shown to preserve old content.
2. No replay/state-hash test (same inputs -> same world), the precondition for refactoring world.c or netcode.
3. No round-trip test that every component survives JSON load/save, nor unknown-key behaviour.
4. Collision: raycast checked in two asserts (test_core.cpp:314-315); no sphere push-out, long-ray, tunnelling,
   corner or slope fixtures; `p2e_world_collide_sphere` is not referenced by tests.
5. Nothing on capacity boundaries for `P2E_MAX_BLENDED`, sound events, or the worst-case arena.
6. No test that rc/ links without the cooker (headless); tests link `p2e_cooker`.
7. PS2/desktop parity is emulator-only and Windows-only (tests/emulator), not in CI as far as the workflow shows.
8. Save: no old-version fixture.
9. Single test binary and file: parallel workers will conflict in it. Split first.

## 8. Proposed tasks

**Coordinator must settle before parallel work (C1-C8):**
C1 PAK 6 layout: header growth (content hash, module mask), whether to add per-asset versions, stable entity
ID section. One bump, not several.
C2 manifest schema: module names, dependency table, location in .p2proj (version 3), naming versus budget
"profile"; scene version 2 policy for unknown components.
C3 simulation boundary: N actors, per-actor input command (quantized) and tick number, what is replicated
state, whether `P2eWorld` becomes opaque; script API version and multi-player calls.
C4 query API (ray/sweep/overlap, layers) signatures.
C5 input action model (shared with C3).
C6 save schema 2 and migration rule.
C7 source layout for new modules (`rc/src/<module>`, staged.yaml globs, CMake lists) and ownership of
world.c, format.h, cook.cpp, project.cpp: these four are the conflict hot spots.
C8 wire conventions (explicit little-endian codec location, packet bound, handshake identity).

| ID | Task | Depends | Owns |
|---|---|---|---|
| P0-1 | Baseline build/ctest record; split unit tests per area | - | tests/unit/**, CMakeLists.txt test lists |
| P0-2 | Golden projects/PAKs, replay state-hash, component round-trip, collision fixtures | P0-1 | tests/unit/**, tests/fixtures/** |
| P0-3 | Doc corrections listed in §1; ARCHITECTURE/roadmap files of spec §14 | - | docs/** |
| P0-4 | Manifest in project + resolver + cooker rejection + editor picker | C2, P0-2 | cook/project.*, new cook/features.*, cook/cook.cpp, editor/app/editor.cpp, main.cpp of p2cook |
| P0-5 | PAK 6 (C1) in one change: cooker, loader, checks, fixtures | C1, C2, P0-2 | format.h, rc/src/pak.c, cook/cook.cpp (after P0-4) |
| P0-6 | Module-aware PS2 build (yaml generation, init gating, budgets) | P0-4, A-02 | runtime/ps2/**, editor/app/build.cpp, cook/budget.cpp |
| P1-1 | Split world.c (transform / 2D / draw / triggers), no behaviour change | P0-2 | rc/src/** |
| P1-2 | Multi-actor + input commands + tick | C3, C5, P1-1, P0-5 | rc/include/p2e/runtime.h, game.h, new rc/src/actor.c, cook.cpp |
| P1-3 | Codec + fuzz (standalone, no world types) | C8 | new net/ (or rc/src/net), its tests |
| P1-4 | Headless server skeleton + server script build | P1-2, P1-3 | new server/, CMakeLists.txt, compiler code moved out of editor/app |
| P1-5 | Query API: DDA ray, sweeps, layers | C4, P0-2 | rc/src/collision.c, cook collision part |
| P1-6 | Save 2 + migration | C6, P0-2 | rc/src/save.c, save.h |
| P1-7 | UI/glyph atlas design and first menu primitives | P0-5 | new rc/src/ui.c, cooker font path, editor inspector |

P1-3 can start immediately after C8 and is the only item with no overlap with the runtime refactor. P0-4,
P0-5 and P1-2 all edit cook.cpp: sequence them.

## Not determined
Whether the baseline builds and passes today; real EE/VU costs and arena use; hardware behaviour; PS2 network
stack and IOP budget (A-02); TinyCC versus gcc script behaviour parity; whether CI is currently green.
