# Development status (2026-12-17)

Milestones 0 and 3 to 10 pass **in PCSX2 and on the desktop only** (with the gaps listed in
`docs/ROADMAP.md`). [Release 0.1.0](https://github.com/johnson-cooper/mercury-engine/releases/tag/v0.1.0) is
published as Mercury Engine under MPL 2.0.
**Nothing has run on a console, and no one has yet listened to the PS2 audio or played with a
real pad.** Emulator results are not hardware results.

| Area | State |
|---|---|
| Isolated PCSX2 instances and MCP proxy | Tested in PCSX2 |
| Shared runtime, cooked format 14 (feature requirements, stable entity IDs, content fingerprint, font atlases, navigation grid, game data, skins, clip events, attachments, world sectors, particle emitters, sky, vehicles, tracks) | Passed desktop integration and the combined private PCSX2 suite, 50 steps (R-069); the M-048 run had 52, of which `sectors` passed only with the emulated Ethernet adapter off (R-071) |
| World sectors | Tested on desktop; in PCSX2 sectors load and release along a camera path, from `host:` and from a disc image with streamed music, and pictures match the editor (R-067). Not tried: USB, memory card, a console, injected read errors, a level made by a person |
| Particles, sky and placed decals | Tested on desktop; in PCSX2 the picture matches the editor with 512 particles, a sky and a mark placed by a script, no late frame (R-068). GS fill cost not measured; no effect made by an artist |
| Arcade vehicles, tracks and chase camera | Tested on desktop; in PCSX2 8 computer cars race in the desktop's order, lap times within 0.13%, no late frame (R-069). No person has raced it; no physical pad; nothing on a console |
| Racing template | Desktop replay from menu to results; in PCSX2 the same order and laps within 1 step, no late frame while racing, best lap kept across a restart (R-070). No person has played or heard it |
| Models with several textures (cooked atlas) | Tested on desktop; in PCSX2 the picture matches the editor in full colour and 8-bit indexed (R-066). No artist-made model tried |
| Skeletal animation (CPU skinning) | Tested on desktop; in PCSX2 the skinned positions match the host and the picture matches the editor. Cost measured in the emulator only; no artist-made character tried. Clip events, attached entities and root motion match the host in PCSX2 (R-064) |
| Health, damage and hitscan calls | Tested on desktop; scripted case in PCSX2 matches the desktop |
| First-person navigation and path following | Tested on desktop; a scripted enemy in PCSX2 matches the desktop |
| Arena shooter sample | A full match from scripted input matches between desktop and PCSX2; not played by a person |
| Dialogue, inventory, quests | Tested on desktop; a scripted quest with memory card save and load matches in PCSX2 |
| Role-playing sample | Finished by replay under both combat rule sets, same lines on desktop and PCSX2; not played by a person |
| Networked arena (desktop) | Server and two to four clients tested on one machine, with simulated loss and delay: prediction, interpolation and rewound rifle shots (R-072); no second computer, no gamepad, no person playing |
| Co-op role-playing game | Scripted players finish it under both rule sets, dropping out and rejoining, on an impaired in-process link; in PCSX2 the console and a desktop client end in the server's state (R-073). No person has played it, no console |
| PS2 network client (arena) | In PCSX2 a match against the server ends in the same state, also with a tenth of datagrams lost; server restart and each setup fault are reported; no late frame (R-071). Predicted play with added loss and delay, and a four-player match, also with no late frame (R-072). No console, no real network |
| Network under a bad link and hostile traffic | Both games ran 30 minutes through a relay on one computer (delay, jitter, loss, duplication, silences, server restarts, leaving and rejoining), on desktop and with the PS2 build in PCSX2; hostile traffic against Release and sanitizer servers (R-074). One run had unexplained pauses in what the console received (M-054). One console at a time, no real network |
| Network racing | Server-decided race for one to four people and computer cars, prediction and smoothing; CTest, ASan, hostile, a 5-minute soak; PS2 client finished two 3-lap races over a lossy link in PCSX2, 0 late frames (R-079). No console, no person |
| Arena match lifecycle, lobby and server configuration | Ready check, countdown, results and a rotation of two maps on the dedicated server; configuration file; bounded log with tick and bandwidth percentiles. CTest, ASan, hostile traffic, a 5-minute soak on desktop; PCSX2 console client through three matches over two maps, 0 late frames (R-076). No 30-minute lifecycle run, no console, no person |
| Menus: d-pad focus and activation | Tested on desktop; driven by injected input in PCSX2 (R-053) |
| TrueType text: UTF-8, wrap, alignment | Tested on desktop; in PCSX2 one view matches the editor's Game view |
| Optional networking foundations | Codec, bounded handshake and two actual desktop UDP loopback clients passed (R-032). Headless two-player server tested over loopback on one computer (R-049); command timing follows simulated round trips up to 800 ms (R-052). Standalone PS2 Ethernet probe passed in private PCSX2. Windowed desktop client checked by scripted input, not played by a person (R-054). The PS2 client is above, emulator only. Retail Ethernet pending |
| PS2 scene loading, per-scene textures, streamed music | Tested in PCSX2 (`host:`, USB, memory card) |
| PS2 mesh submission (prebuilt VIF1 lists) and LODs | Tested in PCSX2; VU1 time not measurable |
| Native C scripts, events, timers, pools, keyframes, fades | Tested on desktop; the sample is played on the PS2 build in PCSX2 |
| Memory card saves (two files per slot, CRC, recovery) | Tested on desktop with injected faults, and in PCSX2 over cold boots and card errors |
| Prefabs (editor-side instances) | Tested on desktop |
| 2D gameplay | Tested on desktop; 2D emulator cases pass |
| 3D: collision, first-person play, triggers, movers, culling | Tested on desktop; the demo is finished by injected input in PCSX2 |
| Cooker (PNG/BMP/TGA/JPEG, OBJ, glTF/GLB, light baking, WAV to SPU2 ADPCM) | Tested on desktop; PNG, BMP and JPEG have no tests |
| Indexed textures (PSMT4, PSMT8) | Tested on desktop; pictures identical to 32-bit in PCSX2 |
| Budget analysis, warnings, performance targets, `p2cook budget` | Tested on desktop |
| Editor (inspectors, scripts in Play, Build and Run, PS2 Budget window) | Tested on desktop by screenshots and scripted drags, Windows only |
| Live telemetry from Build and Run into the editor | Tested in PCSX2 |
| `P2EPERF.TXT` report on SELECT+START | Tested in PCSX2 (`host:`) by injected input |
| PS2 3D renderer (VU1: transform, light, fog, cull, clip; EE reference) | Tested in PCSX2: 13 3D viewpoints match the desktop preview, VU1 and EE pictures identical |
| PS2 2D renderer, scene changes | Tested in PCSX2 |
| Benchmark suite (11 scenes) | PAK 6 integration passed the committed PCSX2 benchmark gate with no regressions or late frames (R-035) |
| PS2 audio | Sounds verified in SPU2 memory (before format 3; not rechecked). Mixer voice choices, SPU2 volume and pitch registers and music fades match the host in PCSX2 (R-062, R-063). Never heard |
| PS2 pad | Connects in PCSX2; gameplay driven by injected input, not by a controller |
| PS2 USB, memory card and disc boot, memory tracking, hardware package | Tested in PCSX2 |
| PS2 MMCE boot | Module stack tested in PCSX2; no MMCE file access has run anywhere |
| Export (game folder, ISO) from editor and `p2cook` | Tested on desktop; exported ISO boots in PCSX2 |
| Editor themes, window layouts, toolbar, status bar | Tested by unit tests and screenshots, Windows |
| Portable editor ZIP (`cpack`) | Run from an unpacked folder on the build machine |
| Extensions, project migration, editor log and recovery | Tested on desktop by unit tests and scripted editor runs |
| PS2 crash screen, soak, recovery, benchmark gate | Tested in PCSX2 |
| Bundled compiler (TinyCC) for scripts and C extensions | Tested on Windows, including the released ZIP; Linux by CI only |
| Setup window (install missing tools) | Windows: PS2Build install run into a scratch folder without the SDK download. Linux and macOS installs never run |
| Linux | CI builds, tests and plays; before TinyCC, a packaged editor played a scripted project under Xvfb (WSL) |
| macOS (13.3 or newer, arm64) | Built and unit tested by CI only |
| Website (GitHub Pages) | 21 pages, links checked at build, measured at 320 to 768 px |
| Physical hardware | Not tested |

Dated test runs since 0.1.0 are in [docs/orchestration/TEST_RESULTS.md](docs/orchestration/TEST_RESULTS.md);
current work is in [docs/orchestration/STATUS.md](docs/orchestration/STATUS.md).
