# Known issues

- The computer driver follows the track points and does not steer around walls, objects or other
  cars: something on its line can stop it for good.
- Vehicles have no jumps, suspension or tyre model, and do not roll down slopes on their own.
- With fog, a very large triangle is fogged evenly across the screen on the console and by
  distance in the editor, so the two pictures differ. Split large floors and walls.
- Nothing has run on a console: cache coherence, PAL, pad removal and loading from USB are unverified.
- MMCE boot has never read a file from an MMCE device (PCSX2 emulates none). It swaps in
  PS2SDK's SIO2, pad and memory card modules, which have not met real pads or cards either.
  Saves go to slot 1, into whatever virtual card the device presents; no game ID is sent.
- By default every ELF carries the MMCE modules, used or not: 145 KB more stripped ELF than
  before. Turn **MMCE boot** off in Project features to leave them out.
- Turning the 2D feature off does not shrink the console build: the 3D overlays and fades use it.
- Disc boot was tried with PCSX2's virtual drive only: no burned media, loader emulation,
  disc swap or DVD-sized image.
- PS2 audio has no volume or pan, and was checked in SPU2 memory and registers, never by ear.
- USB and memory-card boot were only tried in PCSX2. A `host:` or unknown boot device keeps the
  launcher's IOP, where a resident `libsd` could still stop audio from starting.
- The unit of streaming is a whole scene. A level change stops the game while the scene's data
  is read (up to about 1 s from PCSX2's emulated USB stick in the streaming test); nothing
  else streams within a level except music.
- One scene's textures must fit GS memory together, and the resident data plus one scene must
  fit 9 MiB. Each texture takes whole 8 KiB pages, so small ones are not packed.
- Streamed music was checked by SPU2 addresses and counters in PCSX2: nobody has listened to
  it, and real USB or card seek times are untried.
- The hardware test package's streamed music is a sample theme repeated to pass the streaming
  size; no real long track is in it.
- Levels of detail are made by hand and switch abruptly; there is no automatic simplification.
- Objects that move far make their cluster's culling box loose until the scene restarts.
- Indexed textures are quantised per image with no dithering; the preview shows the result.
  Built-in textures are always 32-bit.
- Many moving entities are expensive on the EE: 1,500 spinning cubes, mostly out of view,
  take 5.8 ms a frame in PCSX2, 3.6 of it update. Scripted entity lookups are linear.
- Performance targets are starting values chosen by us, not limits measured on a console.
- The budget window's scene figures describe only each scene's first frame.
- The profiler has no VU1 or GS busy time and no voice count; only the music stream counts
  underruns.
- `P2EPERF.TXT` was only written through PCSX2's `host:`; writing it to USB or a memory card
  on a console is untried, and the write stalls the game for a moment.
- The editor follows the log of the emulator it launched itself; your own PCSX2 needs EE
  console logging on. Following a real launch from the editor UI has no automated test.
- Build and Run from a restarted editor does not close an emulator left by the previous session,
  so two copies would share the ports. `pcsx2-instance.mjs stop` closes both.
- The automated desktop/PS2 picture comparison covers the first-person demo only, not 2D.
  There is no automated editor UI test.
- Developed and tested on Windows. The Linux build has passed tests and played a project under a
  virtual display, not on a desktop session; Build and Run has not been tried outside Windows.
  The macOS app is built by CI only, is unsigned, and has not been used on a Mac.
- The crash screen has been exercised with a test BREAK only; faults that break the graphics
  path, or happen very early, may show nothing.
- An extension approval covers its own folder, not programs or project files its command lines
  point to. Extension programs cannot be given environment variables, and only one runs at a
  time. Importing through an extension is not repeated when the source file changes.
- The packaged editor has run from an unpacked folder on the build machine only, never on a
  clean computer.
- The setup window's install of PS2Build has been run on Windows only up to the program itself,
  into a scratch folder; the download of its compiler and SDK from that window has not. The
  Linux and macOS install buttons have never been pressed.
- TinyCC, which compiles scripts for Play on Windows and Linux, optimizes very little and is
  built from a development snapshot. Linux is exercised by CI only.
- Saved editor layouts are tested without a window; the menus that use them are not.
- Gizmo edits of rotated children under non-uniform parent scale are approximate (shear).
- In first person, pushing into a step with no headroom slides along it per world axis, so a
  step face turned off the axes slows the walker more than a wall would. A walker squeezed by a
  door or lift stays with its feet slightly below the floor until it walks out.
- Collision queries stop working beyond 131072 world units from the origin.
- Tilemaps ignore the rotation and scale of their entity.
- Dragging a child of a rotated or scaled parent in the 2D view moves it in the parent's axes.
- The built-in bitmap font displays ASCII 32 to 95 in uppercase, with a limit of 31 source
  bytes. Import TrueType fonts from sources you trust. The cooker checks common damage, but
  stb_truetype can still crash on malformed font data.
- Opening another scene clears the undo history.
- Point lights exist only in baked vertex colours: they do not reach moving or `Lit` meshes,
  and baking has no shadows or occlusion.
- 3D collision: static colliders are triangles (at most 16384 per scene), moving colliders are
  axis-aligned boxes, the first-person body is two spheres, and nothing pushes it when a mover
  closes on it beyond that sphere push-out.
- glTF import merges every triangle mesh of the file into one mesh with one base-colour
  texture. No skins, animation, morph targets or other material maps; files may not reference
  anything outside their own folder.
- Console fog and vertex colours are interpolated in screen space, so large unsplit triangles
  look different from the desktop preview. The 16-bit depth buffer can z-fight far surfaces
  that nearly touch.
- VU1 and GS time are unknown: PCSX2 does not time them. The VU1 program is barely interleaved,
  it and its batch size were not changed in Milestone 8, and each instance waits for VU1
  before its constants are replaced.
  Its triangle counters are 16 bit (telemetry only). The PCSX2 hardware renderer was not tried.
- The Scene view cannot place entities by clicking on geometry.
- Scripts read fixed pad buttons: there are no named input actions or remapping.
- Play mode picks up new script code only when Play starts again. There is no script debugger on
  either side.
- Scripts are trusted native code: nothing bounds their running time, and a bad pointer can
  crash the editor as well as the game.
- Moving an entity from a script does not move a static mesh collider; only colliders that
  cook as moving (mover, keyframes, scripted box) follow.
- Keyframes animate one entity's transform: no skeletal or blended animation.
- Updating prefab instances changes the open scene only, and writing the prefab file is not
  undone by Undo.
- Only entities and pool slots marked **Saved**, and scripts marked **Saved state**, keep their
  snapshots. Timers and runtime handles are transient. There is one save directory per game,
  no deletion from the game, and no card in slot 2.
- A save blocks the game while the card is written: the first one took about 0.6 s in PCSX2.
  How the save looks in the console's browser, and a card pulled mid-write, are untested.
- Cooking runs on the UI thread; large imports will stall the editor.
- PNG, BMP and JPEG import have no automated test.
- Emulator tooling is Windows-only.
- A shared default PCSX2 install silently shares port 21512 between instances
  (see `docs/EMULATOR_INSTANCES.md`).
- The PS2 network client has never run on a console or a real network. A build with the Network
  feature is only a client of the arena or co-op role-playing server: it has no offline play, and
  another game needs a server built with its own rules.
- Network play predicts movement and looking only: muzzle flash, hit marker, damage, pickups
  and score wait for the server. Only rifle shots are lag compensated.
- A predicted player meets moving colliders where they are drawn, about 130 ms in the past, so a
  moving door or platform would cause corrections. The arena template has none.
- A PS2 client that cannot bind a third or fourth player (a wrong `actor3=` or `actor4=`) in a
  match of three or four only keeps saying that it waits for the other players.
- The PS2 arena client's prediction is bounded (M-053): one reconciliation a frame, at most 24
  replay steps and a 4 ms deadline; over that it shows the server's position and predicts again once
  a replay fits. Over a bad link in PCSX2 that gave up to 44 such switches in a stretch with the
  largest jump 1.7 world units, so a player on a very bad link can see a small snap. Peak
  reconciliation fell from 7.8 to 4.2 ms. Not measured on a console.
- In one of two earlier 30-minute arena runs the PS2 client twice received nothing for 5 to 11 s,
  showed that the server was gone and rejoined after Start. A repeat on current code showed one
  47 s gap that matched a USB storage reset of the host's drive (Windows event log), not the
  engine, and no other gap; the original cause is still not known (M-054, open).
- A network silence longer than the server keeps a seat (arena 15 s, co-op 5 s) needs Start on
  the PS2; the desktop clients do not reconnect and must be restarted. A flood that fills a
  socket's buffers loses real datagrams too.
- Network racing (M-056): never played by a person or on a console; the console's car in the tests
  is driven by a test pilot. The PCSX2 `network` step's co-op turns case once failed under low host
  memory and passed when rerun and in a full suite; the cause is not found.
- Match lifecycle (M-055): a late joiner is seated and spectates until the script's own respawn
  (about 2 s); a reconnecting client takes a free seat like a new one and is refused as full while
  all are held; map numbers in `rotation` are ordinal (1 is the startup scene, then PAK order);
  with one seat the HUD reads "N OF 1". It has run on desktop and in PCSX2 only, 5 minutes of
  soak, never 30, and never with a person.
- Network play has no authentication: someone who knows a player's address, port and session
  number can stop that player being heard until they join again.
- A changed `NETWORK.CFG` is read again only while the game is showing that it cannot use it;
  otherwise restart. The server address is IPv4 only. ps2link's own network stack is not
  supported.
- `p2cook budget` does not count the network's memory, and `p2cook export --elf` cannot tell
  that a supplied ELF was built without the feature.
- Co-op role-playing: it cannot be saved; your own walking is not predicted, so it lags by the
  round trip; some messages still say "you" for the party. A PS2 client that lost its connection
  can be refused as full for about 2 s, until the server frees the seat; press Start again. The
  desktop client and server have no `--actor`, so `actor=` in `NETWORK.CFG` is only of use
  against a server built for that entity.
- A co-op build exported with `p2cook export` has not been booted from the exported files.
- With PCSX2's Ethernet adapter enabled, a sector read from a disc image made one frame late,
  also in builds without the feature. The cause is not known and no console has been tried.
