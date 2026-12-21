# Decisions

Why things are the way they are. The contracts themselves are in
[INTERFACE_CONTRACTS.md](../INTERFACE_CONTRACTS.md); 0.1.0 design choices are in the architecture
documents. Add an entry when a choice would be hard to reconstruct or costly to reverse. Change a
decision by adding a new entry that names the old one.

## D-001 PS2Build is the only PS2 build system
- From the specification. CMake is for desktop and host tools.
- Alternative: hand-written Makefiles against the PS2SDK.
- Trade-off: one build path to test; we depend on PS2Build releases, and SDK updates need approval.

## D-002 Integration on `mercury/integration`; `main` only with approval (2026-12-14)
- Rationale: the orchestration prompt; the released 0.1.0 stays as published.
- Trade-off: CI and the website see nothing until the user authorizes a push.

## D-003 Features are listed in the project file, format 3 (2026-12-14)
- `2d, 3d, audio, music-stream, save, mmce`; only modules that exist. Older projects get all;
  an unknown name is refused; the cooker refuses content that needs a disabled one.
- Alternatives: infer from content (cannot express saving or MMCE, which content does not show);
  settings per export (the desktop preview and the console could then differ).
- Trade-off: older editors drop unknown keys silently, hence the format version raise.

## D-004 Disabled features are compiled out, everything defaults to on (2026-12-14)
- Defines gate the code; the generated `ps2.yaml` drops modules, libraries and IOP targets. A call
  into a missing feature fails like a missing device.
- Alternatives: hand-kept build files per profile; relying on the linker to drop unused code
  (it kept modules and pools that were referenced but never used).
- Trade-off: more conditional code to test. 2D is not gated: fades and overlays use the same quads.

## D-005 One generator for the build file, in the cooker library (2026-12-14)
- `tools/asset_cooker/staging.cpp`, used by the editor and by `p2cook ps2yaml`, which the emulator
  tests call. Replaces the JavaScript helper M-005 first had.
- Alternative: keep the test helper as a second reference implementation.
- Trade-off: the emulator tests need a built `p2cook`; in return they build what users get.

## D-006 Optional modules live in `runtime/<module>/` (2026-12-14)
- Networking first (`runtime/net/`): staged only for projects that enable it, depending on the
  core and never the reverse.
- Alternative: in `runtime/common/src`, which every build compiles.

## D-007 New per-project cooked data goes into one PAK 6 change (2026-12-14)
- The PAK header has no spare field and every blob shares one version.
- Alternative: a version raise per addition.
- Trade-off: module mask, content hash and stable IDs wait for M-007 together.

## D-008 Replace a failing Codex worker with a Claude worker (user, 2026-12-14)
- On a usage limit, crash or stall: keep its worktree and commits, stop it, continue with Claude
  (or, for a small remainder, the coordinator) instead of waiting.
- Trade-off: the next review may not be by the opposite model; say so when it is not.

## D-009 One implementation worker at a time for now (2026-12-14)
- Because of B-002; the prompt allows two.

## D-010 A private PCSX2 instance per worktree (0.1.0)
- Other projects run PCSX2 on this machine. See [EMULATOR_INSTANCES.md](../EMULATOR_INSTANCES.md).

## D-011 Orchestration memory in the repository (user, 2026-12-14)
- `docs/orchestration/`, updated as work happens, checked by `tools/orchestration/check.mjs`.
  The roadmap and task records moved here; old paths point to them. The public capability matrix
  stays in `DEVELOPMENT_STATUS.md`; benchmarks and console results stay in their files.
- Alternatives: copies beside the old files (two to keep true); relying on Orca state and chat
  history (lost with a session, and Orca had already drifted: M-002 showed blocked).
- Trade-off: a commit or two of bookkeeping per task.

## D-012 Codex orchestration, implementation and independent review (user, 2026-12-15)

- Supersedes D-008 and the provider assignments in the launch prompt. Codex holds integration
  authority. Workers and reviewers use separate Codex contexts, with isolated worktrees as
  appropriate. Claude requires explicit owner authorization.
- Retain sequential heavy builds until current resource use is known. Read-only review and
  disjoint source work can run beside a build. Preserve all worker branches and worktrees.

## D-013 Network wire framing (C8, 2026-12-15)

- Version 1.0 has a 28-byte little-endian header with explicit widths, 32-bit sequence numbers,
  a 32-packet acknowledgment window and a 1200-byte datagram cap. The initial handshake uses
  a nonzero nonce, content fingerprint and server-issued session followed by READY.
- Considered 16-bit sequences and network byte order. Using 32 bits extends the serial-number
  comparison window for long sessions. Explicit little-endian loads match existing cooked-data
  conventions and keep both host and EE parsing portable.
- UDP reliability and game state remain session/replication policy. The codec has fixed message
  layouts and no dependencies on sockets or the game simulation.

## D-014 Cooked PAK 6 layout (C1, 2026-12-15)

- Append module requirements and a streaming-friendly stored content hash to the header.
  Content flags exclude save and MMCE, so the same cooked assets can boot from different media
  and save-disabled builds can still report the missing-device result.
- Store authored 64-bit IDs and a compact 16-bit sorted index in separate immutable sections.
  This costs ten bytes per entity before section padding and keeps the existing world arena and
  hot entity stride. Sorting dense entities by ID would break parent-first ordering.
- Compute the whole-file hash offline. A full-file runtime hash pass would defeat streaming
  startup, and the stored hash alone provides no integrity or authentication.

## D-015 Desktop IPv4 datagrams (M-018, 2026-12-15)

- Expose a C99 datagram interface with IPv4 octets and numeric ports, caller-owned socket
  storage and one owner per socket. Desktop access uses a separate optional library.
- Each send represents one datagram. Receive uses a bounded scratch datagram and commits
  output only on success. An undersized caller buffer consumes the message and reports the
  required size, so there is no hidden retry queue.
- A single transport interface lets the future server and an opt-in PS2 adapter share framing
  expectations while platform initialization and link recovery stay separate.

## D-016 Collision query boundary (C4, 2026-12-15)

- Preserve existing entry points and add geometry masks and deterministic hit results for
  the cooked grid and moving boxes.
- The first implementation does not change PAK 6. Defer author-defined layer data to
  a later cooked layout contract. The query masks still let callers select which of
  the two current geometry classes to include.
- Measure candidate visits on repeatable fixtures before relying on traversal speed.

## D-017 Bounded LAN handshake (M-020, 2026-12-15)

- The session layer owns no sockets and uses caller-owned storage with a fixed maximum of
  16 pending or connected slots. Transport callbacks and monotonic time are supplied by callers.
- HELLO and READY have bounded retries. Server entries expire independently of new traffic.
  Replies match the established endpoint and sent sequence before changing receive state.
- Gameplay payloads, public service authentication and Internet deployment are later work.

## D-018 Claude primary, Codex preferred worker, mutual fallback (user, 2026-12-15)

- Supersedes D-012. Claude coordinates, decides architecture, integrates and does quality
  assurance. Codex implements, debugs, tests, optimizes and reviews when it has usage.
- When Codex is exhausted, unfinished Codex tasks move to Claude workers in the same worktrees.
  When Claude is exhausted, Codex takes over coordination from these records. When both return,
  the first arrangement is restored. The table is in `AGENTS.md`.
- Trade-off: reassigning a task part way costs the new worker a re-read of the brief and diff.
  It avoids waiting on a reset time that has already moved once (M-009).

## D-019 Server fills short input gaps (M-012, 2026-12-15)

- For a tick with no command the server repeats the slot's last applied state for up to 15
  ticks (250 ms), then applies neutral.
- Neutral at once, the earlier draft, turns one lost packet into a release and a new press of
  every held button (M-025 finding 5). Never timing out would keep a lost player running.
- `p2e_actors_step` is unchanged: a missing command there stays neutral. The server supplies
  the repeated command.

## Not yet decided

C3 (simulation boundary), C5 (input actions), C6 (save schema);
whether networking uses lwIP on the EE (M-013 will tell); CPU or VU1 skinning
(the audit advises starting on the CPU). See [ROADMAP.md](ROADMAP.md).

## D-020 Only trusted fonts are supported (M-014, 2026-12-15)

- `stb_truetype` makes no safety guarantee for damaged or hostile files. Fonts are project assets
  the developer chooses, and only trusted ones are supported. This is stated in the known issues.
- The cooker still refuses the ordinary damage cases found by M-031 with an error, not a crash.
- Not chosen: a full TrueType validator (large, never complete) or another rasterizer (a new
  dependency).
- Trade-off: opening an untrusted project can crash, or worse, the editor. Revisit before the
  editor is offered for projects from strangers.

## D-021 Skinning limits are memory bounds, with a cooker warning (M-037, 2026-12-16)

- C15's limits stay: 16 skinned instances and 12,288 skinned vertices a scene. In PCSX2 skinning
  costs about 1 ms per 1,000 vertices, so a scene at the limit cannot also hold 60 Hz (R-061).
- The cooker warns above 6,144 skinned vertices in a scene. It does not fail the cook: a scene
  may keep most of them out of view, or run at 30 Hz by design.
- Not chosen: lowering the limit (it would forbid those scenes) or VU skinning now (the CPU path
  is the reference it will be compared with).
- Also accepted from the worker: module bit 6, baked light refused on skinned instances, a cull
  distance allowed.

## D-022 Mixer choices C16 left open (M-038, 2026-12-16)

- Accepted from the worker: 3D pan is the camera-right part of the direction to the source, easing
  to the centre within one unit; 2D pan is the horizontal offset over 320 pixels; a source at
  exactly the range is silent; steps are counted in the world, so no platform reads its audio
  device to time a voice.
- Consequence accepted: dropped steps under load make the mixer hold a voice as busy longer than
  the SPU2 plays it. It never cuts a sound early for that reason.

## D-023 Loop and music fade behaviour (M-041, 2026-12-16)

- Pitch control for loops is included though the task did not ask for it: engine sounds in the
  racing slice need it, and it shares the command that levels use.
- A music transition is a fade out and then in, tied to the scene's **Fade (s)**. Not chosen: a
  crossfade (needs a second music voice and stream) or a separate music fade setting (a format
  change for one value).
- Consequence accepted: existing projects with a scene fade now fade their music as well.
- Accepted from the worker: the handle counter is not saved. Saving it would change the save
  format to guard against a script that keeps a handle in a saved variable.

## D-024 What M-040 builds (2026-12-16)

- Built: authored clip events, attachment sockets, root motion offered to scripts (contract C18).
- Not built: animation state machines (C scripts are the logic system) and bone LOD (posing is
  about 0.2 ms of a 1.46 ms character in PCSX2, R-061). Reasons are in C18.
- Root motion is reported, not applied, so that the engine never moves a character through a wall.

## D-025 M-040 accepted choices (2026-12-16)

- Clip time is a whole number of 1/60000 s ticks. Without it the console and the desktop could
  fire an event one step apart. It changes C15's stored time by less than a tick, and a speed
  below about 0.0005 now holds the pose. Accepted.
- The other choices the worker made where C18 was silent are accepted and written under C18 "As
  built".
- The gizmo defect the worker found is real editor work of its own (M-042), not part of M-040.

## D-026 Several textures per model by a cooked atlas (2026-12-16)

- A model with several base colour images gets one atlas and remapped UVs at cook time (C19).
- Not chosen: one mesh instance per material. It is more general (blending per material, tiling)
  but changes culling, detail levels, skinning and the PAK format, and costs a texture switch per
  material on the console. It remains possible if a game needs those.
- The atlas is built from the model file at each cook, not saved as an asset at import, so it
  cannot fall behind the model.

## D-027 M-043 accepted choices (2026-12-16)

- The border is inside the cell, so that two 256x256 images still fit 512x512.
- An atlas that alone would stop a build is left out with a warning. C19 asked both that atlases
  count in the budgets and that no project stops building; this keeps the second.
- The worker's other choices are written under C19 "As built".

## D-028 What world sectors stream (2026-12-16)

- Only meshes and textures stream. Entities, scripts, sounds, static collision and navigation
  stay with the scene (C20), so persistent IDs and saves do not change and the floor cannot be
  missing while data is read.
- Not chosen: additive scenes with their own worlds. It reaches larger levels, but needs
  cross-world queries, IDs and saves. A level is bounded by the scene limits (2,048 entities,
  16,384 collision triangles); if a game outgrows them, that is a later task.

## D-029 M-044 accepted choices, two fixes, and checking from a disc (2026-12-16)

- The worker's choices where C20 was silent are accepted and written under C20 "As built".
- A SIF server holds one pending request whoever sends it. A second EE thread needs a server of
  its own on the IOP, not only a client of its own.
- A change to how the console reads while frames go on is checked from a disc image too. From
  `host:` a read is too short for anything that waits on it to show: the full suite passed with
  both defects in place. `sectors.mjs` now runs the disc path.
- Not chosen: the reader asking the main thread to take the lock. It would avoid the second
  server, but a long frame would then stall the read.

## D-030 How particles, sky and decals are done (2026-12-16)

- Particles are a feature of their own, bounded at 16 emitters and 512 particles a scene, with a
  seeded generator so that desktop and console agree. Not chosen: particles as pooled entities,
  which would cost an entity, a transform and a draw each.
- The sky is one panorama on a sphere. Not chosen: a six-faced box, which needs six textures in
  1.3 MiB of GS memory.
- Decals stay flat quads. Runtime marks are pooled entities placed with the hit normal. Not
  chosen: projected, clipped decals, whose cost and complexity no planned slice needs.

## D-031 M-045 accepted choices and the close of P2 (2026-12-16)

- No cooker warning for particle cost. C21 asked for one above the count that costs 2 ms, and no
  load within the 512 limit did. The limit itself fails the cook.
- Particle counts, ages and colours are integers and positions are floats. They are presentation:
  not saved and not replicated, so last-bit differences between machines do not matter.
- Known difference, older than M-045: across a very large triangle with fog the console spreads
  the fog evenly on screen and the editor by distance. Recorded in KNOWN_ISSUES, not fixed.
- P2 is closed on the full suite of the M-045 code, which includes the two M-044 fixes, and a
  benchmark run with no regression (R-068).

## D-032 M-046 accepted limits (2026-12-16)

- The computer driver follows the track points and does not steer around walls, objects or other
  cars. A track has to keep the line between points clear. Not chosen: avoidance, which no
  planned slice needs yet.
- A vehicle in an unloaded or disabled sector stands still and keeps its race state.
- No jumps, suspension or tyre model: a car leaving a ramp falls.
- A track needs 3 points and 2 checkpoints. An unfinished one blocks a build and cooks as no
  track, so the scene can still be viewed while it is made.
- Where a car is on the track is judged by the nearest leg, not the nearest point, and a car put
  back goes to the last point behind it.

## D-033 M-047 racing slice choices (2026-12-17)

- A hard wall hit stalls a car for 0.75 s. It is a rule of the template's script, not of the
  engine: without it, riding the walls cost nothing. Not chosen: wall friction or damage in the
  vehicle code.
- The template saves the best lap only at the results or on leaving a race, since a card save
  stalls the game.
- The rivals' difficulty was set with three recorded pad bots, not by a person. It may need
  changing after someone plays.

## D-034 M-048 PS2 network client choices (2026-12-17)

- `network` is off unless chosen, in new and old projects, and is not a PAK module: it costs
  memory most games do not need, and the same PAK serves the server and both kinds of build.
  So `p2cook export --elf` cannot tell that a supplied ELF was built without it.
- A network build is a client only. Not chosen: offline play in the same ELF, which needs a
  menu to choose and both update paths.
- The player edits `NETWORK.CFG`. Not chosen: on-screen address entry, which needs a font and
  an input screen in the runtime.
- Private emulator instances keep Ethernet off (`setup` and `suite.ps1` set it); the network
  checks turn it on for their own runs.

## D-035 M-049 prediction and four-player choices (2026-12-17)

- Wire 2.0 replaces 1.0 without keeping it: nothing released speaks either.
- Only movement and looking are predicted. Shots, damage, pickups and score wait for the server.
- Only a person's rifle ray is lag compensated, at most 30 ticks (500 ms). Drones and pulse
  bolts are judged in the present.
- Others are drawn 8 ticks behind the newest snapshot, two snapshot intervals.
- The third and fourth players' counters are packed into shared variables, since the 64
  variables are a fixed limit. The view reads none of the packed ones.

## D-036 M-050 co-op role-playing choices (2026-12-17)

- Every `PARTY_SNAPSHOT` is the complete state, at most about 830 bytes. Not chosen: deltas,
  which need acknowledged baselines for a saving the measured 3 to 5 KB/s does not call for.
- No prediction of one's own walking: this game is slow and top-down, and the task left it open.
- One script for both games. The server sets `var[31]`, so single player takes the old paths.
- Shared bag, quest and level; health per player; who opens a talk or bag leads it.
- A silent seat is freed after 5 s (30 s elsewhere would leave the other player waiting).
- No saving: the server has no storage and a party has no owner of the save.
- The `network` feature no longer needs `3d`; the arena-only modules are still built only with it.
- The second body is found by the template's entity ID, as the arena does.
- A conversation's box is hidden on the tick it closes (coordinator): single player showed it
  empty for one frame, a co-op client could hold that for four ticks.

## D-037 M-051 seats stay open under unfinished joins (2026-12-17)

- When reservations hold every seat that nobody sits in, the server welcomes a further HELLO and
  keeps nothing: the session ID is derived from the endpoint, seat, second and a per-run value,
  and the READY that returns it takes the seat. No wire change. Not chosen: a shorter reservation
  (a slow link loses it), more reservation slots (a flood fills any number).
- It is not authentication; a stranger who completes the handshake still takes a seat.
- The open console stall and the replay cost are separate tasks (M-054, M-053) rather than a
  reason to hold M-051: its acceptance is the session, faults injected and figures recorded.

## D-038 M-052 the music reader runs below the file server (2026-12-17)

- The reader is at IOP priority 120, the ROM's file server at 96. A disc read does not let a
  thread of its priority or below run until it returns, and the server carries out every EE file
  call and printed line, so a read that had to seek held a frame for the seek (35.5 ms measured).
  Eight slots are seconds of music, so the reader can wait its turn.
- Not chosen: holding the EE's prints while the stream reads (the EE cannot see the stream's
  reads, and it would hide the wait, not remove it); a logging thread (a second thread at the
  same SIF server, D-029).
- The test delay (`P2E_MUSIC_DELAY_MS`) and the trace live in `tests/emulator/sectors_timing.c`
  and are put in with `--wrap`; no game carries them.

## D-039 M-055 the match lifecycle lives in runtime/net (2026-12-17)

- `netmatch` is a bounded state machine with no game rules: the server steps it each tick and the
  world only while playing; a game supplies LOAD_MAP, BEGIN, FINISH, TIME_UP events. Racing
  (M-056) reuses it. Not chosen: lifecycle in the arena script (every game would copy it, and a
  client could not tell which state the server is in).
- Ready is an ordinary button on the existing INPUT path, so there is no new message kind; the
  state travels as 2 more bytes in the WORLD_SNAPSHOT body prefix and the header stays 2.0. The
  arena fingerprint string is bumped (`MERCURY-FPS-2`) so an older arena peer is refused at the
  handshake, not misread. Not chosen: a new message kind or wire 2.1 (more code on the console
  for no gain).
- The configuration file is data only: numbers, an IPv4 address, flags and two plain paths;
  nothing from it reaches a shell. The log has no addresses and two files bound its size.
- Map numbers in `rotation` are ordinal (the startup scene, then PAK order): scene IDs are not
  stable across a re-cook.
- `tools/asset_cooker/staging.cpp` (outside the worker's list) got one source added; accepted.

## D-040 M-056 network racing choices (2026-12-18)

- A separate profile and packet (RACE_SNAPSHOT, kind 10) rather than the arena's snapshot: a car
  needs lap, checkpoint and place, not hit points and shots, and a snapshot of four cars is 238
  bytes. Header stays 2.0 (as PARTY_SNAPSHOT); the fingerprint `MERCURY-RACE-1` keeps other peers out.
- The server runs no script: the race rules are in C on the engine's vehicle step and race rules, so
  server and client share one step at 1/60 s. The vehicle step itself was not changed.
- The client predicts only its own car and replays the unacknowledged commands (bounded; 0.5 ms
  worst on the console in PCSX2); other cars are interpolated. Car-to-car contact is the server's.
- The console's test driver is test-only code (`network_race.c`); a person would use the pad.

## D-041 M-053 the console's replay is bounded (2026-12-18)

- The PS2 arena client coalesces local reconciliation after the receive drain, uses the newest
  same-scene snapshot, replays at most 24 unchanged controller steps with a 4 ms deadline checked
  between steps; if a replay cannot finish it shows the server's state in that frame and sends and
  keeps controls as before. Speculation resumes on the first replay that fits. The same collision
  step as the server is kept.
- Trade-off accepted: a visible snap (largest 1.7 world units in the harsh stretch) instead of a
  long frame. Not chosen: a cheaper collision query in replay (it would make prediction disagree
  with the server), spreading the replay over frames (debt grows without bound under loss).
- A single collision step is indivisible and its cost depends on the scene; the 6 ms target was
  measured under the soak's scene only.

## D-042 M-064 saves are opt-in snapshots, schema 3 (2026-12-18)

- Decision: C26. Entities and prefab pool slots marked "Saved" keep position, rotation, health and the
  enabled flag; "Saved state" keeps the 64-byte script state, guarded by a behaviour hash and an authored
  layout version (a mismatch is rejected, not restored). Limits 64, 32 and 32; over capacity writes
  nothing and reports it. Cap 9,600 bytes. Old saves load unchanged; handles are still never saved.
- Why: the user asked for it. Opt-in keeps a project that marks nothing at the old small save, and the
  bounds keep memory-card writes short (about 0.47 s in PCSX2 for the sample).
- Not chosen: saving every entity and every script blindly (16 KiB of script state alone; the layout can
  change with the next cook), and saving handles (not stable).


## D-043 M-065 editor-only Hierarchy folders and subfolder trees (2026-12-19)

- Hierarchy folders (`SceneFolder` in `Scene`, optional `folder` ID on root `Entity`) are editor-only
  JSON metadata ignored by `cook.cpp`, so organizing large scenes into nested folders uses zero
  `P2E_MAX_ENTITIES` slots and zero PS2 memory. Entities can still be grouped into an `Empty`
  parent (`Group in new Empty`) when runtime transform parenting is wanted.
- Scene-view visibility (`Hide`/`Show` per entity or folder) is tracked in the editor and masked on
  `P2eWorld::visible` only while rendering/picking the editor Scene view, leaving `entity.enabled`,
  Game view, Play, and exported PS2 PAKs unchanged.
- `Project::sceneFiles()` now scans `scenes/` recursively and `Project` adds `assetFolders()`,
  `sceneFolders()`, `moveAsset()` (moving file + `.meta` to keep IDs; refusing multi-file `.gltf`
  to avoid breaking relative URIs), and `moveScene()` (updating `startupScene` and `Trigger`/`Script`
  scene references).
- `Scenes` is a separate dockable panel (`kScenes` in `Panel`, docked alongside `Assets` and `Console`),
  with `Tree` and `List` modes and folder management, so users can browse and organize scenes at a
  glance without overloading the top menu bar.

## D-044 M-066 persistent global HUD merge and batch folder import (2026-12-19)

- Global HUD authoring stores an optional `hudScene` path in `project.p2proj` and per-scene
  `showHud` (default `true`, serialized as `"hud": false` when disabled) in `.p2scene`. During
  cooking (`cook.cpp` -> `mergeGlobalHud`), the HUD scene's entities are appended to opted-in scenes
  (promoting HUD sprites/texts to screen space and bumping their layer above world items), while
  cooking `hudScene` itself does not duplicate its own entities.
- Why merge at cook time: keeps `P2E_FORMAT_VERSION` unchanged (14), leaves `P2eWorld` / PS2 runtime
  code untouched, naturally shares the active world's persistent `$v`/`$f` variables and entity/script
  queries across scene transitions, and includes HUD textures accurately in per-scene GS VRAM
  budgets and resident PAK packing without duplicating entities in `.p2scene` files.
- Batch asset import adds multi-file selection in the native import dialog, recursive
  `Project::importAssetFolder(...)` (preserving subfolders under `assets/` and skipping companion
  glTF `.bin`/image files already referenced by a glTF in the same batch), and folder drag-and-drop
  handling in the editor window.

## D-045 M-067 Runtime UI bindings (`P2eUi`) and 256-variable Save Schema 4 (2026-12-20)

- **Transient UI separate from saved state:** `P2eUi` is allocated inside `P2eWorld`'s arena
  (`P2E_UI_BINDINGS = 64`, `P2E_UI_TEXT_BYTES = 64`, `P2E_UI_BARS = 16`, `P2E_UI_FOCUS_SLOTS = 8`,
  ~6 KiB per world), keeping transient HUD values out of `P2eGame` and save files, avoiding BSS
  multiplication across networked `3 × P2eGame` structs, and requiring zero heap allocation or PAK
  format change (`P2E_FORMAT_VERSION` stays `14`). Values format once on change and short-circuit on
  unchanged writes; `{ui:<key>}` expands directly from pre-formatted buffers.
- **Non-destructive visibility & player lock:** `p2e_set_visible` / `p2e_ui_set_panel_visible` toggle
  `P2E_ENTITY_ENABLED` without resetting child flags, transforms, or script state (preserving
  `p2e_activate`/`p2e_despawn` semantics unchanged). `p2e_set_player_control(w, 0)` pauses 2D/FPS
  player movement and triggers while keeping the camera alive behind open HUD menus; desktop Play
  automatically routes Arrow/WASD keys to D-pad edges in FPS scenes while `player_control == 0`.
- **256 persistent variables (`P2E_VARS = 256`) with Schema 4 trimmed-tail encoding:** 256 variables
  (1 KiB raw array) was selected over 128 (tight for large RPGs) and 512/1024 (larger EE stack
  frames in `p2e_save_slot` and larger MC caps) as the balanced default (+3.0 KiB total offline EE
  BSS+stack). Schema 4 (`P2E_SAVE_MAX_BYTES = 10368`, 11 MC clusters max) trims trailing zero
  variables above 64 so small games still write 292-byte (1-cluster) bare saves; Schema 1 (288 B,
  pinned via `P2E_SAVE_V1_VARS = 64`), Schema 2 (<= 2,048 B), and Schema 3 (<= 9,600 B) all load and
  zero-extend `v64..v255`, while older Schema-3 runtimes refuse to overwrite Schema-4 saves (C6).
  Network wire replication subsets (48 Arena / 32 Party) stay unchanged to fit within the 1,200-byte
  datagram budget.

## D-046 M-068 Paragraph multi-line text flag and viewport snapping (2026-12-20)

- Paragraph mode adds `bool multiline = false` to `p2e::Text` (serialized only when true) and
  `P2E_TEXT_MULTILINE` (`4u`) to `P2eText::flags` in PAK 14 (no PAK version bump), keeping legacy
  single-line bitmap text behavior (`31` byte cap and warning) 100% unchanged while enabling
  multi-line `\n`, space word wrap, `Left`/`Center`/`Right` alignment, 1.25x bitmap line spacing,
  and up to `127` bytes on the built-in bitmap font as well as TrueType fonts.
- Viewport snapping adds `snapEnabled`, `snapMove3D`, `snapRotate`, `snapScale`, and `snapMove2D`
  to `Editor`, exposed in the Scene toolbar (`Snap` + `Grid...` popover with presets and
  `Snap selected now`). Holding `Ctrl` mid-drag temporarily toggles snapping, and 3D gizmo snaps
  both pass the step to `ImGuizmo::Manipulate` and quantize the decomposed local transform to avoid
  floating-point drift.

## D-047 M-069 Runtime UI capacity expansion, O(1) hash table, and lifecycle APIs (2026-12-20)

- **Expanded transient capacities (`p2e/runtime.h`, `#ifndef`-overridable):** `P2E_UI_BINDINGS`
  expanded `64 -> 256`, `P2E_UI_BARS` expanded `16 -> 32`, `P2E_UI_FOCUS_SLOTS` expanded `8 -> 16`,
  `P2E_UI_TEXT_BYTES` kept at `64`. `P2E_VARS = 256` and `P2E_SCRIPT_STATE_BYTES = 64` are strictly
  unchanged; `sizeof(P2eGame)` (`8,912` B), `sizeof(P2eWorld)` (`1,744` B), `p2e_script_abi()`, PAK
  14, and Save Schema 4 remain unchanged.
- **O(1) open-addressing hash index with backward-shift deletion (`runtime/common/src/ui.c`):**
  linear scanning 256 bindings (`20+ KiB`, >2.5x the PS2 EE 8 KiB L1 D-cache) on every update or
  text token draw would risk EE cache thrashing. Using a fixed 512-bucket `uint16_t` index table
  (`1,024` B, `<= 50%` load factor) with backward-shift deletion (zero tombstones across unbounded
  create/remove cycles) and a 256-entry `uint16_t` free-slot stack (`512` B) keeps lookup and update
  flat O(1) (`2.6 ns/op` at 64 vs `2.6 ns/op` at 256 bindings) with zero heap allocation. Total
  `p2e_ui_memory()` is `23,968` B (`23.41 KiB`, `+18,384` B over v0.6.2, `3.51%` of the `512 KiB`
  scene arena).
- **Lifecycle management (`p2e/game.h`, C28):** added `p2e_ui_remove_binding`, `p2e_ui_set_group`,
  `p2e_ui_clear_group`, `p2e_ui_has_binding`, `p2e_ui_binding_count`, `p2e_ui_unbind_bar`, and
  `p2e_ui_clear_focus` (plus `*_id` variants). String-keyed setters compute the key hash and any
  leading dot-prefix group hash in a single pass so dotted keys (`"shop.price"`) auto-group while
  `p2e_ui_set_group` covers arbitrary or `*_id` keys. Compact bar and focus arrays avoid scanning
  unused slots and guard entity indices against scene-transition staleness.

## D-048 M-070/M-071 Editor multi-selection and PS2Build stripped + unstripped ELF export (2026-12-20)

- **Multi-selection model (`Editor` + `Document`):** `Editor::selected` remains the primary focus
  entity alongside `std::set<Id> selectedEntities` (with `selectedAssets` and `selectedScenes` for
  Assets and Scenes panels), preserving full compatibility with single-entity tools and CLI
  `--select` (now supporting comma-separated names). `Editor::topLevelSelection()` filters out
  selected descendants of already-selected ancestors so multi-entity transforms, duplicates,
  deletes, reparents, and folder moves never double-apply. Batch operations (`removeMany`,
  `duplicateMany`, `reparentMany`, `moveEntitiesToFolder`, `groupManyInEmpty`) commit as one atomic
  undo step. 3D multi-gizmo transforms snapshot initial world matrices at drag start around the
  group centroid to avoid Euler/parent drift; 2D multi-drag snaps the lead item and applies the
  exact same offset to all selected items to preserve relative spacing.
- **PS2Build ELF stripping and dual export (`BuildManager` + `package.cpp`):** `BuildManager`
  automatically runs PS2Build's `mips64r5900el-ps2-elf-strip --strip-all` (located cross-platform
  via `findEeStrip`) as a non-blocking post-build phase, preserving `.p2e_pak` and reducing
  `game.elf` by ~76% (`2,748,856 -> 661,360` bytes) while keeping the unstripped debug ELF as
  `game.unstripped.elf`. `GamePackage::unstrippedElf` (optional, default empty for backward
  compatibility) ships both ELFs on export: `GAME.ELF` (stripped, booted by `SYSTEM.CNF` /
  launchers) plus `GAME_UNSTRIPPED.ELF` in exported folders and `GAME_DBG.ELF` (strict ISO 9660
  Level 1 8.3 name, sorted ascending in the directory table) inside exported ISO images. `p2cook
  export` accepts optional `--unstripped <debug.elf>`, and CI's `ps2` job strips and uploads both
  `game.elf` and `game.stripped.elf`.

## D-049 M-072 Viewport click-through cycling, selection lock, and Inspector widget ID isolation (2026-12-21)

- **Click-through cycling + drag-under-overlap (`viewport.cpp`):** `pickAll2D` (ordered by layer
  descending, then reverse scene order) and `pickAll3D` (ordered by ray hit distance ascending)
  return all overlapping entities under the cursor. When an already-selected entity is in the hit
  stack, mouse-down keeps it active for immediate dragging (so overlapping sprites never steal a
  drag), and a clean mouse-release within `MouseDragThreshold` cycles to the next hit in the stack.
- **Selection Lock & Dropdown (`viewport.cpp`, `editor.hpp`):** Viewport toolbar adds a `Lock`
  toggle (`Editor::selectionLocked`) and a `Pick...` / `Sel: <Name>` dropdown listing overlapping
  hits under the last click (`Editor::lastViewportHits`) plus a searchable entity list. While
  locked, Viewport clicks and marquee drags never switch away and 2D drags move the locked entity
  even under overlapping sprites.
- **ImGui widget ID & draft isolation (`inspector.cpp`, `game_data.cpp`, `budget_panel.cpp`,
  `editor.cpp`):** Dear ImGui caches active `InputTextState` buffers by widget ID; because
  single-entity Inspector fields previously shared identical IDs across entities (`Text##value`,
  `Text##bitmap`, `Name`, `Tag`, etc.), switching entities mid-edit copied the previous entity's
  buffer into the newly selected entity. Scoped all entity widgets to the entity's 64-bit ID (and
  scene properties to `scenePath`, sound asset properties to asset ID, budget targets to project
  root), called `ImGui::ClearActiveID()` on selection switches, list removals, and undo/redo, and
  cleared Game Data drafts + pushed stable record IDs on array reorder/delete/undo/redo.

## D-050 M-073 Viewport drag fast path and single-run release CI (2026-12-21)

- **Four stacked viewport performance bottlenecks fixed (`renderer.cpp`, `editor.cpp`,
  `viewport.cpp`, `inspector.cpp`):**
  1. `GlRenderer::prepare(const P2ePak&, std::uint64_t revision)` tracks `preparedRevision_` so
     unchanged `GAME.PAK` revisions return in O(1) instead of byte-hashing every texture and mesh
     in `GAME.PAK` at 60 Hz.
  2. `Preview::syncTransform(s)` updates `P2eWorld::entities[idx]` (matching `cook.cpp`'s ZYX
     Euler-to-quaternion order) and calls `p2e_world_transforms(&world_)` in place during 2D
     drags, 3D single/multi-gizmo transforms, and Inspector `Transform2D`/`Transform3D` drags,
     deferring full `cook()` + nav/BVH/PAK rebuild to a single pass on mouse/widget release.
  3. `Editor::frame()` defers `analyzeBudget()` (pixel-by-pixel RGBA32 `countColors` + software
     draw simulation) while `ImGui::IsMouseDown(Left) || ImGui::IsAnyItemActive()`, running it
     once on release without flickering the Budget panel.
  4. `Editor::touchTransform(s)` preserves `cachedBrowserRevision` when already current so live
     transform drags do not trigger 3 recursive `assets/` + `scenes/` filesystem scans per frame.
- **Single-run release CI (`.github/workflows/ci.yml`, `docs/CI.md`):** Added a lightweight `gate`
  job that checks `git ls-remote --tags` for `refs/tags/v*` pointing at `${{ github.sha }}`
  (matching both lightweight and annotated `^{}` tags). When a release pushes `main` and `v*`
  atomically (`git push --atomic origin mercury/integration:main vX.Y.Z`), the redundant branch
  CI run skips cleanly while the tag run executes the full 3-OS desktop + sanitizers + PS2Build +
  website + draft release pipeline once. Normal non-release pushes to `main` and pull requests
  continue running full CI unchanged.
