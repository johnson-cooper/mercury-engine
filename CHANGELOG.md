# Changelog

## 0.6.6 (2026-12-21)

- **Viewport movement & transform editing performance fix:** eliminated four stacked per-frame
  bottlenecks that made dragging entities in the Viewport (and dragging Transform sliders in the
  Inspector) slow:
  1. `GlRenderer::prepare` now caches by PAK revision instead of byte-hashing every texture and
     mesh in `GAME.PAK` on every 60 Hz frame.
  2. Live 2D dragging, 3D single/multi-entity gizmo transforms, and Inspector `Transform2D` /
     `Transform3D` drags now update `P2eWorld` entity transforms and bounds in place via
     `Preview::syncTransform(s)` + `p2e_world_transforms` (microseconds per frame) instead of
     running a full scene cook, nav-grid/BVH rebuild, and `GAME.PAK` repack on every mouse-move
     frame; a single clean full recook runs automatically when the drag ends.
  3. PS2 Budget analysis (`analyzeBudget`, which decodes RGBA32 textures pixel-by-pixel for color
     counts and simulates scene draws) is deferred until interactive drags finish instead of
     running on every frame while dragging.
  4. Live transform drags no longer invalidate the Assets/Scenes filesystem browser cache on every
     mouse-move frame.
- **Single-run release CI:** added a lightweight `gate` job in `.github/workflows/ci.yml` so atomic
  release pushes (`main` + `v*` tag on the same commit) skip the duplicate branch CI run while the
  tag run executes the full Windows/Linux/macOS, sanitizer, PS2Build, website, and draft release
  pipeline once. Regular pushes to `main` and pull requests remain unchanged.

## 0.6.5 (2026-12-21)

- Viewport click-through cycling for overlapping objects (2D & 3D): repeated clicks at the same
  spot cycle through every overlapping sprite, text, or 3D mesh underneath the cursor, while
  dragging an already-selected underlying entity moves it directly without an overlapping entity
  stealing selection.
- Viewport selection lock & dropdown picker: added a compact **Lock** toggle and **Pick... / Sel**
  dropdown in the Viewport toolbar showing overlapping items under the last click plus a searchable
  list of scene entities; locking selection prevents Viewport clicks from changing selection and
  lets you drag a locked 2D sprite even underneath larger overlapping sprites.
- Fixed Inspector text-box cross-entity copy bug and related ImGui widget ID/state leaks: scoped
  all Inspector widgets to each entity's 64-bit ID (as well as scene paths and sound asset IDs),
  cleared active ImGui widget state on selection switches, list removals, and undo/redo, and fixed
  matching draft/ID reuse in the Game Data and PS2 Budget target editors.

## 0.6.4 (2026-12-20)

- Editor multi-selection and bulk operations:
  - **Hierarchy:** `Ctrl+Click` toggle, `Shift+Click` range select, `Ctrl+A` select all visible
    entities, multi-entity drag-and-drop reparenting and folder moves, and bulk context menu
    actions (`Duplicate`, `Delete`, `Group in new Empty`, `Move to new folder / root`, `Hide /
    Show`, `Enable / Disable`), all as atomic single-undo-step operations.
  - **Viewport (3D & 2D):** `Ctrl+Click` toggle, `Shift+Click` add, click-and-drag marquee box
    selection on empty space, selection outlines for all selected entities, moving/rotating/scaling
    multiple 3D entities together around their group centroid via the gizmo, moving multiple 2D
    entities together while preserving relative spacing, and multi-entity `Snap selected now`.
  - **Inspector:** multi-selection summary with batch 3D/2D offset nudging, Enable/Disable all,
    Hide/Show all, batch Tag assignment, Group, Duplicate, and Delete.
  - **Assets & Scenes:** `Ctrl+Click` / `Shift+Click` multi-select with bulk drag-and-drop moving
    across folders, bulk context-menu folder moves, bulk texture format changes, and double-click
    asset assignment across all compatible selected entities.
- PS2Build ELF stripping and dual stripped/unstripped export:
  - During the PS2Build process, the built EE ELF is automatically stripped with
    `mips64r5900el-ps2-elf-strip --strip-all` (preserving `.p2e_pak`, reducing ELF size by ~76%).
  - Games exported with PS2Build now include **both** the stripped and unstripped ELFs: `GAME.ELF`
    (stripped, booted by `SYSTEM.CNF` / homebrew launchers) alongside `GAME_UNSTRIPPED.ELF` in
    exported folders and `GAME_DBG.ELF` (ISO 9660 8.3) inside exported ISO images (plus optional
    `--unstripped <debug.elf>` on `p2cook export` and both ELFs uploaded in the CI `runtime-elf`
    artifact).

## 0.6.3 (2026-12-20)

- Expanded runtime UI capacities (transient, zero heap, compile-time `#ifndef` overridable):
  increased `P2E_UI_BINDINGS` from 64 to 256, `P2E_UI_BARS` from 16 to 32, and
  `P2E_UI_FOCUS_SLOTS` from 8 to 16 (`23,968` bytes / `23.41 KiB` in the scene arena; `P2E_VARS = 256`,
  `P2E_SCRIPT_STATE_BYTES = 64`, `P2eGame`, `P2eWorld`, PAK 14, and Save Schema 4 unchanged).
- O(1) hash lookup for PS2 EE performance: replaced linear binding scans with a fixed 512-bucket
  open-addressing hash index table (`<= 50%` load factor) using backward-shift deletion (zero
  tombstones) and an O(1) free-slot stack, keeping lookup and update cost flat from 64 to 256
  bindings, plus dense compaction for progress bars and focus slots.
- Runtime UI binding lifecycle management: added `p2e_ui_remove_binding` /
  `p2e_ui_remove_binding_id`, `p2e_ui_set_group` / `p2e_ui_set_group_id`, `p2e_ui_clear_group` /
  `p2e_ui_clear_group_id` (with automatic dot-prefix grouping on string-keyed setters),
  `p2e_ui_has_binding` / `p2e_ui_has_binding_id`, `p2e_ui_binding_count`, `p2e_ui_unbind_bar`, and
  `p2e_ui_clear_focus`, with stale-entity bounds guards and automatic re-sync when removed progress
  keys are re-created.

## 0.6.2 (2026-12-20)

- Paragraph (multi-line) text: added `Paragraph (multi-line)` mode on `Text` components (`multiline`
  in `.p2scene`, `P2E_TEXT_MULTILINE` flag in PAK 14) and an `Add -> Paragraph` preset, enabling
  multi-line text editing (`Enter` for newlines), word wrap (`Wrap width`), alignment (`Left`,
  `Center`, `Right`), and up to 127 bytes on both the built-in bitmap font and TrueType fonts.
- Viewport snapping: added optional `Snap` toggle and `Grid...` settings popover in the Scene view
  toolbar for 3D position (m), rotation (deg), scale step, and 2D position (px) with quick presets,
  mid-drag `Ctrl` temporary toggle, and a `Snap selected now` action.
- Runtime UI bindings and progress bars (`P2eUi`, transient, zero heap): added `p2e_ui_set_int`,
  `p2e_ui_set_float`, `p2e_ui_set_text`, `p2e_ui_set_progress` (and `*_id` variants), `{ui:<key>}`
  text tokens (with automatic ASCII `32..126` glyph harvesting for TrueType fonts), and
  left-anchored sprite progress bar binding (`p2e_ui_bind_bar`, `p2e_ui_set_bar`).
- Non-destructive panel visibility and menu control: added `p2e_set_visible`,
  `p2e_ui_set_panel_visible`, `p2e_set_player_control` (with automatic desktop FPS keyboard D-pad
  routing while menus hold control), `p2e_set_focus`, `p2e_ui_menu_update` (per-tag focus memory),
  multi-column wrap preservation, and focused sprite highlighting.
- Persistent variable expansion and Save Schema 4: increased `P2E_VARS` from 64 to 256 (`{v0}` to
  `{v255}`) with trimmed-tail variable encoding in Schema 4 (`P2E_SAVE_MAX_BYTES = 10368`), keeping
  292-byte bare saves for projects using `v0`–`v63` and preserving full loading of Schema 1, 2, and
  3 saves.
- Added 14-skill RPG Global HUD sample (`samples/skills_hud/`), using only 14 persistent XP
  variables (`v0`–`v13`) with dynamic runtime UI bindings and zero persistent UI variables.

## 0.6.1 (2026-12-19)

- Persistent global HUD scene: added `Project::hudScene` (with `New -> Global HUD scene` /
  `Set as global HUD` / `Clear global HUD` in `Scenes` and the `Scene` menu) and per-scene
  `Scene::showHud` opt-out (`Show global HUD` in the Scene Inspector) plus a Viewport `HUD` preview
  toggle. The cooker automatically merges the global HUD scene into every opted-in scene across scene
  transitions with zero PAK format changes and without duplicating entities in scene files.
- Batch asset import: enabled multi-file selection in the asset import dialog, added recursive
  `Import folder...` (`Project::importAssetFolder`, available from `File` and `Assets -> Import...`)
  that preserves subfolder structure under `assets/` and avoids duplicating companion glTF
  textures/buffers, and added folder drag-and-drop onto the editor window.

## 0.6.0 (2026-12-19)

- Hierarchy organization and visibility: added editor-only nested Hierarchy folders (`folders` in
  `.p2scene`, zero PS2 runtime cost), entity grouping (`Group in new Empty`), a `By type` view mode,
  expand/collapse controls, and Scene-view visibility (`Hide`/`Show`) toggles.
- Assets panel organization: added folder tree view mirroring `assets/`, `By type` grouping, folder
  creation/deletion, importing into a chosen folder, and drag-and-drop asset moves that keep asset IDs.
- Scenes panel: added a dockable `Scenes` panel (`View -> Scenes` / `Scene -> Scenes panel`) with
  recursive `scenes/` folder tree discovery, folder creation/deletion, scene creation in subfolders,
  drag-and-drop scene moves (updating startup scene and `Trigger`/`Script` links), and startup-scene
  toggling.

## 0.5.0 (2026-12-18)

- Expanded the website with sample walkthroughs, an editor manual, a native C API reference
  generated from headers, cooker and project file references, and offline manual search.
- Save schema 3 supports opt-in entity and script snapshots and active pool slots. The PS2 Budget
  panel shows worst-case save size. Schema 1 and 2 saves still load.

## 0.4.0 (2026-12-18)

- The editor inspects glTF materials and skin clips, reports their cooked texture and skinning costs,
  and previews clips in the Scene view with playback and scrubbing.

- The Scene view can draw cooked collision and navigation, check spawn and level geometry,
  and probe a path between two points using the runtime search.

- The Network replication inspector shows snapshot fields, packet sizes and bandwidth across
  client counts for Arena, co-op and Racing. It also displays available live playtest counters.

## 0.3.0 (2026-12-18)

Network racing, a server-side match lifecycle, server export for all three network games, and a
bounded prediction cost on the PS2. **Nothing has been run on a real PlayStation 2**; the PS2 side is
checked in PCSX2 only and no person has played the network games.

- Network arena on the PS2: the client's movement prediction now takes at most about 4 ms of a
  frame however many commands are unanswered; on a very bad link it may briefly show the server's
  position instead (a small snap). Measured in PCSX2 only.
- The dedicated-server export and **Play with N clients** now cover the racing game too.
- **Network racing**: one to four people and up to three computer cars race *Sunspur Circuit* on the
  new dedicated server `netplay_racing_server`, with the same ready check, countdown, results and
  next-track flow as the arena. Your own car is predicted; the others are smoothed. A PS2 build with
  the Network feature can play it. Checked in PCSX2 and with scripted clients only; nobody has played
  it over a network. Wire protocol: new packet kind 10; rebuild servers and clients together.

## 0.2.1 (2026-12-18)

Release 0.2.0 was tagged but never published: its checks failed on Linux and macOS. 0.2.1 is the
same plus the changes below.

- Fixed: a first-person walker pressing into a wall that is turned off the grid axes could stop
  dead instead of sliding, depending on how the processor rounds (seen on Linux and macOS test
  runs). Measured in PCSX2 and on Windows and Linux (WSL); macOS untried.
- Dedicated-server export (`p2cook export-server`, and the editor's export dialog) for the arena and
  co-op games, with a commented `server.cfg` and a README, and a **Play with N clients** item in the
  editor's Play menu that starts a local server and two to four desktop clients. Windows only so
  far; Linux and macOS untried.

## 0.2.0 (2026-12-17)

A general-purpose engine release: materials and animation, sectors and streaming, effects,
vehicles and racing, networked play, and the editor tools for them. **Nothing has been run on a
real PlayStation 2.** The PS2 side is checked in PCSX2 only, and no person has played the network
games. See [known issues](KNOWN_ISSUES.md) and [what has been tested](DEVELOPMENT_STATUS.md).

- Arena server: a match lifecycle (ready check, countdown, results, next map), a rotation of
  up to eight maps, score and time limits, a `--config` file, and a bounded log with tick time,
  bandwidth and memory figures. The arena template has a second map, *Cooling Yard*. Desktop,
  bot and PS2 clients follow the server's map changes and show the match state. Arenas built
  before this change cannot join one built after it (the fingerprint changed); the co-op game is
  unchanged. Checked on desktop and in PCSX2 only.
- Fixed: a game that streams music from a disc could drop a frame when a line was printed or a
  file call made while the music's read was seeking, for example just after a world sector
  loaded. The music reader now runs below the ROM's file server. Measured in PCSX2 only.
- A dedicated server's seats can no longer all be held by join requests that are never
  finished, which kept real players out. Both networked games have now run for 30 minutes over
  a deliberately bad link and under hostile traffic, on one computer, with the PS2 side in PCSX2
  only. Rebuild the servers; the wire protocol has not changed.
- Two-player co-op for the role-playing template, *The Quiet Bell*, on the new dedicated server
  `netplay_rpg_server`. The bag, quest and level are shared and each player has their own health;
  a downed player can be helped up, and either can drop out and rejoin. The desktop client or a
  PS2 build with the Network feature can play, and the feature no longer needs 3D. A co-op game
  cannot be saved. Scripted players only, and the PS2 side in PCSX2 only.
- **Network** feature (off unless you turn it on): a PS2 build of the arena joins the
  dedicated server over the console's Ethernet adapter as one of its two players. Settings go in
  `NETWORK.CFG` beside the game, and the screen says what is wrong when it cannot connect.
  Checked in PCSX2 only, never on a console or a real network. The feature adds lwIP's license
  to exports.
- Network arena for two to four players, with your own movement predicted, other players drawn
  smoothly and rifle shots judged against what the shooter saw (up to half a second back). The
  wire protocol is now 2.0; rebuild the server and clients together. New call
  `p2e_actor_hitscan`. No person has played it over a network.
- New template, **Racing**: *Sunspur Circuit*, three laps against three computer drivers, with a
  countdown, lap times, position, results and a saved best lap. Edit `data/track.txt` and run
  `p2cook racetrack` to change the circuit. Checked in PCSX2 with replayed input; no person has
  played it yet.
- Arcade vehicles, the `vehicles` feature (3D, on in new projects): **Vehicle**, **Track point**
  and **Chase camera** components, up to 8 cars a scene, checkpoints, laps and lap times, a
  computer driver, and a camera that follows a car without passing through walls. The pad,
  the computer or a script drives. 8 cars cost about 0.45 ms of
  EE time a frame in PCSX2; nothing is measured on a console. The default PS2 ELF grows by about
  18 KB of code. Turn the feature on in an existing project's features.
- Particle emitters, the `particles` feature (2D and 3D): a **Particle emitter** component for
  sparks, smoke and the like, up to 16 emitters and 512 particles a scene. Scripts call
  `p2e_emit`, `p2e_emission` and `p2e_particle_count`. New projects have the feature on; turn it
  on in an existing project's features. 512 particles cost 0.9 to 1.7 ms of EE time a frame in
  PCSX2; what large ones cost to fill on a console is not measured. The default PS2 ELF grows by
  about 70 KB with debug information, 10 KB of it code.
- A sky for 3D scenes: pick a panorama texture as the scene's **Sky**, with a tint.
- Decals: a built-in **Quad** mesh, and `p2e_place_on_surface` to put it on a wall or floor, for
  example where `p2e_hitscan` hit. Marks are not projected onto uneven surfaces.
- Rebuild script libraries and the PS2 ELF for this release's cooked format, PAK 14.
- World sectors, the `sectors` feature (3D, on in new projects): a **Sector** component marks part of a
  level whose meshes and textures are loaded as the camera approaches and released behind it,
  while the game runs. Scripts can read a sector's state, pin it, and get an event when it has
  loaded or gone. Objects, scripts, collision and saves stay as they were. Rebuild script
  libraries. The default PS2 ELF grows by about 100 KB with debug information, 15 KB of it code.
  From a disc a sector of 860 KB takes about 0.7 s in PCSX2 with music playing.
- glTF models with several textures: with no texture chosen on the mesh renderer, the cooker
  combines the model's images into one atlas of at most 512x512, in the format set on the model
  asset. Tiled UVs are not supported this way and are drawn untextured, with a warning. Import
  such a model again if its images were separate files.
- Fixed: the Scene view's move, rotate and scale gizmo could not be dragged. Editor panels now
  move only by their title bar or tab.
- Animation events, attachments and root motion on the **Skin** component. Name a time in a clip
  and the entity's scripts get that event. Give a child entity an **Attach to joint** and it
  follows the joint, up to 16 a scene. Turn on **Root motion** and scripts read the movement with
  `p2e_skin_root_motion`. Clip time now advances in steps of 1/60000 s. The default PS2 ELF grows
  by about 5.1 KB stripped.
- Looping sounds: turn on **Loops** on a sound asset and scripts can start it (`p2e_loop_sound`,
  or `p2e_loop_sound_at` at a position), then change its volume, pan, position or pitch and stop
  it. Up to 8 a scene. The default PS2 ELF grows by about 4.3 KB stripped.
- Music fades with the scene: where a scene has **Fade (s)** above 0, its music now fades in, and
  fades out when the next scene has different music. Existing projects with a fade, including
  those made from the gameplay and RPG templates, sound different here. Set the fade to 0 to
  switch at once, which also removes the picture fade.
- Sound mixing: scripts can set a sound's volume, pan and priority (`p2e_play_sound_ex`), play
  it at a world position (`p2e_play_sound_at`) and set the effects and music volumes. Desktop Play
  now picks voices the way the console does: 16 effects (was 8) and the music. Looping sounds are
  not effects and are ignored. Rebuild script libraries. Fixes desktop Play reading streamed music
  from the wrong place in the file. The default PS2 ELF grows by about 2.3 KB stripped.
- Skeletal animation: a skinned glTF mesh gets a **Skin** component, scripts play and blend its
  clips (`p2e_skin_play`), and the PS2 skins it on the CPU. Turn on the `skinning` feature; it
  reserves 386 KiB on the console. Up to 32 joints, two weights a vertex, 16 characters and
  12,288 vertices a scene. In PCSX2 it costs about 1 ms per 1,000 vertices, so the cooker warns
  above 6,144.
- TrueType fonts: import a `.ttf` you trust and pick it on a Text component, with word
  wrapping and left, center or right alignment. Text is UTF-8, up to 127 bytes. The built-in
  bitmap font is unchanged. Adds about 3.5 KB of EE code.
- Cooked PAK 14 stores content fingerprints, required-module bits, stable entity IDs, font
  atlases, skins, clip events, attachments, world sectors, particle emitters, the sky, vehicles
  and tracks. Existing source projects can be recooked. Rebuild the matching PS2 ELF for a
  PAK 14 export. CLI export checks the supplied ELF before creating a folder or ISO.
- Combat calls for scripts: entity health, damage and death events, and a hitscan that stops at
  walls. No weapons or enemies are built in.
- Navigation for first-person scenes: turn on the scene's navigation grid and scripts can ask
  for paths round static walls and walk entities along them, a bounded part of one search in
  each step. Adds about 3.6 KB of EE code, and about 2.2 KB more for scripts that use it.
- Arena shooter template (`p2cook new <folder> <name> arena`): two weapons, three bots, pickups,
  respawn and score. New call `p2e_place_fps_player` for scripts. In desktop Play, F is R1 in
  first-person scenes, and a gamepad's shoulder buttons now work as L1 and R1.
- Role-playing game template (`p2cook new <folder> <name> rpg`): The Quiet Bell, a village and a
  dungeon with real-time or turn-based combat, chosen at New Game. New call `p2e_item_held`.
- Two-player arena over a network, on desktop: `netplay_arena_server` and
  `netplay_arena_desktop`. Scripts can mark a behaviour as a view and address the second
  player.
- Items, quests and dialogue: edit them in **File > Game data**, show them with text tokens and
  drive them from scripts. They are saved with the game; the largest save grew from 296 to
  1,868 bytes. Adds about 5.7 KB of EE code.
- Menus: `p2e_menu_update` moves a highlight between tagged items with the d-pad and activates
  the focused one with cross. The Lantern Keeper title screen uses it, so its controls changed
  from cross / square to choosing New Game or Continue.
- Fixed: a damaged PAK with an empty entry could pass a streamed scene load and crash the game.
- Added optional host UDP, packet codec and bounded session-handshake components for
  multiplayer development. The standalone Ethernet probe passed in private PCSX2.
  Physical Ethernet validation is pending.
- Fixed: first-person walkers no longer sink at the foot of a steep slope, pass through thin
  walls or step up into low ceilings. New collision queries: rays, segments and swept spheres.
  The controller costs more: the sample walkthrough's update rose from 173 to 252 us in PCSX2.
- Added a fixed-step call that drives two 2D characters with separate inputs, and a headless
  two-player server built on it for multiplayer development, with a windowed client for
  keyboard or pad (source builds only, see `docs/MULTIPLAYER.md`). Tested over loopback on one
  computer only.
- Saves use a new versioned layout. Saves written by 0.1.0 load and are upgraded at the next
  save. A game built with 0.1.0 sees the new files as damaged and can overwrite them.

- Project format 3: a project lists the engine features it uses (File > Project features); the
  cooker refuses content that needs one that is off. Older projects keep every feature and are
  upgraded on open, keeping a backup.
- Console builds leave out the 3D renderer, audio, streamed music, card saves and MMCE modules a
  project switches off. With 3D, audio, saves and MMCE all off, the program loads about 0.4 MB
  less on the EE and leaves about 0.27 MB more IOP memory free (measured in PCSX2,
  `docs/MEMORY_BUDGETS.md`).
- PS2: a second telemetry series covering every frame, including saves and scene loads; IOP
  memory measured whether or not audio runs; a diagnostic program in the hardware test package.
- Fixed (PS2): a timed-out DMA could be followed by another submission into memory still in use.
- Fixed: saving a scene kept light and fog only if it had a mesh, wrote a non-finite number as a
  value that would not load, and moved a level of detail past an empty one.

## 0.1.0

First public release, under the Mozilla Public License 2.0 (samples CC0).

- The editor is Mercury Engine, with its icon.
- Extensions: menu commands, asset importers and after-export steps, off until approved. Those
  written in C are compiled by the editor.
- A C compiler (TinyCC) comes with the editor on Windows and Linux: scripts need no Visual
  Studio, CMake or Python.
- "Set up your tools": says what is missing and installs it when asked.
- Fixed: on Windows, projects in folders with letters outside the system's code page.
- Project format 2; older projects are upgraded when opened, keeping a backup.
- Editor log, notice after an unclean exit, autosave before Play, survival of an error in a
  frame, Help menu.
- PS2: a crash screen with registers and build id; visible recovery from audio start and card
  errors; `P2E_MMCE=0` to drop the MMCE modules.
- Soak, recovery and crash tests in PCSX2, and a benchmark gate against a recorded baseline.
- Linux package and macOS app bundle; continuous integration with leak and memory checks.
- Website with walkthroughs.
- Budget window: memory, GS, audio and scene tables, warnings that lead to their object,
  performance targets saved with the project, and a profiler for measurements from the game.
- `p2cook budget`, and a generated benchmark project with a PCSX2 runner.
- PSMT4 and PSMT8 textures in the cooker, the preview and the PS2 renderer.
- PS2 frame telemetry each second and a `P2EPERF.TXT` report on SELECT+START.
- A scene that needs more than the runtime's arena is now refused at cook time.
- Cooked format 3: materials, vertex colours, lighting, fog, batch bounds, static collision.
- 3D runtime: frustum culling, first-person controller, 3D triggers, switches and movers.
- Cooker: glTF/GLB import, light baking, the "Relay Station" first-person template.
- Editor: 3D material, light, player and collider inspectors, scene light and fog, collision
  volumes in the Scene view, first-person Play.
- PS2 renderer: VU1 transform, lighting, fog, culling and clipping, with an EE reference build.
- PS2 boot from USB and memory card, memory tracking and a hardware test package.
- Cooked format 2: tilemaps, sprite animation, player, triggers, movers, text, sound and
  several scenes in one PAK.
- Shared 2D gameplay runtime, WAV to SPU2 ADPCM, and a generated two-level platformer.
- Editor: 2D view, tilemap painting and collision flags, new component inspectors, new and
  open scene, Play with keyboard, gamepad, sound and level transitions.
- PS2 runtime: batched GS sprites, scene changes and frame-time telemetry.
- PS2 audio: looping music and one-shot effects through `libsd` and a small IOP module.
- Emulator tests for transforms, dense batches, level changes and restart.
- Fixed: the editor viewport drew translucent texels too dark.
- Per-worktree PCSX2 instances and port-pinning MCP proxy.
- Shared C runtime, cooked format v1 and asset cooker.
- Desktop editor: projects, hierarchy, inspector, assets, viewport with gizmos, undo/redo,
  autosave, budget panel, Build and Run.
- PS2 research, budgets and a GS/pad probe built with PS2Build.
- PS2 runtime loads `GAME.PAK` and draws textured meshes and sprites, with a VU1 path for
  fully visible meshes and EE clipping for the rest.
- Cooker, editor and Build and Run refuse scenes over the GS texture or 9 MiB PAK limit.
- `pcsx2-instance.mjs status|stop` also find emulators launched by the editor.
