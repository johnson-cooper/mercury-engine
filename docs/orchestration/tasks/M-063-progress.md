# M-063 progress

Base `dd649e1`, branch `johnson-cooper/mercury-manual`. The startup orchestration check reports
worker registration and synchronization against the shared records; those are coordinator-owned.
The existing integration tree's 0.4.0 cooker and M-060–M-062 installed editor were reused.
Scratch projects and captures are under `%TEMP%/mercury-manual-20261218140205`.

## Walkthroughs

Executed `p2cook new <scratch>/<template> Manual <template>`, `p2cook cook
<scratch>/<template>/project.p2proj <scratch>/<template>/GAME.PAK` and `p2cook budget
<scratch>/<template>/project.p2proj` for platformer, firstperson, gameplay, arena, RPG,
racing and benchmark. Each exited 0. `new ... empty` exited 1 because Empty 3D is an editor
template. Ran the installed editor with `<project> --play --game --frames 12 --screenshot
<scratch>/<template>/play.png` for all seven. All exited 0 and produced captures.

| Page | Evidence and gap |
|---|---|
| first-2d-game | Platformer cook, budget and Play startup. Interactive edits and export pending. |
| first-3d-level, first-person | First-person cook, budget and Play startup. Door interaction and custom room steps pending. |
| first-script, top-down, menu-hud | Gameplay cook, budget and Play startup. Coin snippet, menu and HUD edits pending. |
| save-load | Gameplay cook and Play startup. Play input and persistence rerun pending. |
| arena, racing, rpg | Template cook, budget and Play startup for each. Individual controls and full manual games pending. |
| benchmark-scenes, check-budgets | Benchmark cook and Play startup, budget command for every CLI template. Live timings pending. |
| model-animation | R-083 installed editor preview and scrub and CTest. Direct manual rerun pending. |
| sound-music, import-assets | Generated assets cooked. Listening and editor import reruns pending. |
| host-game | R-081 and R-083 editor and network evidence. Fresh local playtest and export pending. |
| debug-crash | Existing crash diagnostics evidence. No fresh injected crash. |
| play-on-console | Existing emulator boot evidence. Fresh emulator and all console runs pending. |

`python tools/website/build.py` built 37 pages with links and images checked. No release or
hardware run was performed. Next are the editor manual, script API, command and format
reference, guides, search, and site acceptance test.

## Editor and scripting reference

The installed editor's startup captures and R-083 provided panel evidence. The editor menu,
shortcuts and Scene view pages were also checked against `editor/app` and `editor/viewport`.
No full interactive menu pass was run. The C API page is rendered from native declarations and
event macros at build time. The example projects and existing gameplay guide carry complete
examples. Examples for each individual call are still pending.

`ctest --test-dir ../ps2game-engine/build -C Release -R 'core\.(platformer|firstperson|sample|racing|arena|rpg|audio|gameplay|skinning|budgets|menus|save)' --output-on-failure --parallel 2`
passed 10/10 in 170.66 seconds. `python tools/website/build.py <scratch>/mercury-manual-stage`
built 40 pages. Next are the cooker and format reference and guide collection.

## Tools, formats and guides

Ran the bare cooker (exit 2), `new <folder> Manual`, `racetrack <racing-project>`,
`ps2yaml <arena-project> runtime/ps2/staged.yaml <output>`, `cook <platformer-project>
<output> scenes/level2.p2scene` and `budget <platformer-project> scenes/level2.p2scene`.
Each valid command exited 0. Ran the installed `p2cook export-server <network-racing-project>
<empty-folder>`, which exited 0 and generated GAME.PAK, the racing server, server.cfg and README.
Ran the installed editor with `<network-racing-project> --show replication --play-clients 2
--screenshot <scratch>/network.png`, exit 0 with a capture and isolated editor settings.
Separately launching the exported server and testing remote clients are pending, as is rerunning
game folder and ISO exports.

| Page | Verification |
|---|---|
| editor-manual, scene-view | Menu and viewport source; installed-editor Play starts and racing inspector capture. Interactive menu coverage pending. |
| scripting-reference | Header-generated declarations, notes and event names. Per-call examples pending. |
| cooker-reference | Help output, command dispatch and exit paths, executed commands above. |
| project-formats | Project and scene writer plus generated template JSON; public PAK definitions. |
| server-settings | Shared parser, multiplayer guide and generated racing configuration. |
| tool-environment | Editor and packaging source. Only the settings-directory override was rerun here. |
| cookbook | Mapped to template, editor and gameplay guide features. Individual recipe reruns pending. |
| performance | Memory Budgets, Budget Tools and Benchmarks. Fresh profiler and console runs pending. |
| net-concepts | Multiplayer and sample rules, checked with the local racing playtest. |
| faq, troubleshooting, glossary | Source manuals, tool setup and known issues. Individual fault reproduction pending. |
| development-status, benchmarks, genres, known-issues, release-notes | Directly render repository sources. |

Next is offline navigation and search, the CI site test and browser verification.

## Site and late verification

- Configured both reused host builds as 0.3.0 before the release version bump. Their
  relevant code states are the integration authoring merge `f63a6a9` and the installed
  authoring candidate `6a2a8be`. Updated the walkthrough labels to use the source commits.
- `python tools/website/build.py` and `python tests/website_check.py` passed with CI's
  Markdown 3.10. 55 pages, 596 title/heading records and 131 API identifiers checked.
  The site test includes a broken link and picture rejection check. No deployment was run.
- Opened the built site directly as local files in Orca. Entered `p2e_request_save` and
  got one result. Clicked it through to the corresponding reference anchor. Viewed the
  search, native API and platformer screenshots. Layout adjustment after that check
  gave anchored headings clearance beneath the sticky header and kept the sidebar
  accessible on long pages.
- Ran the installed editor with `<platformer> --export <scratch>/ps2-platformer` and
  `CMAKE_BUILD_PARALLEL_LEVEL=2`. It exited 0 and produced the four export files using
  PS2Build v2026.11.11. Ran `p2cook export <platformer> <folder> --elf <exported-elf>`
  and the same command with an ISO destination. Both exited 0.
- Ran the exported server with `--config server.cfg --port 0 --join 1` from its own folder.
  It loaded the config and listened on loopback for two seats, then exited 1 as expected
  when the one-second join wait expired without clients.
- Extracted the first-script coin example and built it with the bundled
  `tcc -I <installed>/runtime/common/include -c <scratch>/coin.c -o <scratch>/coin.o`.
  It exited 0. Added the script to a fresh scratch platformer and attached it to a
  Script-only trigger at the player's start. Ran the installed editor with
  `--play --game --frames 12 --import <scratch>/extra-sprite.tga --screenshot <scratch>/coin-test.png`.
  It exited 0, produced a capture and copied the imported TGA. UI authoring actions and
  listening remain to be checked.
- Private PCSX2 setup succeeded. Initial ELF launch encountered `spawnSync netstat UNKNOWN`
  and a Node heap allocation failure. A status check succeeded with a bounded Node heap.
  Retried with `node --max-old-space-size=128 tools/emulator/pcsx2-instance.mjs launch
  --elf <exported-elf>` and the same command with `--iso <exported-iso>`. Both exited 0
  and logged a frame-120 heartbeat with 119 updates, zero dropped updates and a connected
  emulated pad. Stopped the private instance after each boot with the wrapper. Logs are
  `manual-elf-emulog.txt` and `manual-iso-emulog.txt` in the scratch project folder. No
  new USB, memory card, audio listening, crash injection or retail console test was run.

Full manual interaction coverage and individual examples for all C calls remain open.
The declarations and event names are covered by the site check. No timing or retail hardware
claims were added. Integration review, publishing and the shared orchestration records are
coordinator work. Free space at the end of the emulator checks was 4.11 GiB on E:.

The final build and site check passed again after `39d346d`. The final
`node tools/orchestration/check.mjs` exited 1 because WORKERS.md lacks the manual and
save-state worktree entries and STATUS.md still points at `f8facd5`. Those shared files
remain coordinator-owned. The worker tree was clean, its private emulator was stopped,
and E: had 4.04 GiB free at the final check. Review the five implementation and
verification commits ending at `39d346d` before integration.

## Follow-up depth pass

Rebased the worker branch onto `e7022ce` after the first manual merge at `7607b84`.
Reused the installed build at `6a2a8be`. New scratch projects and logs are under
`%TEMP%/mercury-manual-deep`; the E: floor remains 4 GiB. Source-synced orchestration
records remain coordinator-owned.

- Arena. Ran `p2cook new foundry-practice "Foundry Practice" arena`, followed by
  `cook` and `budget` on its project. Edited the Pump housing Z coordinate from 3.1
  to 2.3 in the scratch JSON scene, then repeated cook and budget. Both versions
  passed. The installed editor's Play capture exited 0. The attempt to reproduce the
  earlier coordinate-driven probe capture exited 1 without a PNG. Ran
  `ctest --test-dir ../ps2game-engine/build -C Release -R '^(core.arena|level_inspection)$'
  --output-on-failure --parallel 2`, with 2/2 passing.
- Racing. Generated `sunspur-practice` with `new ... "Manual Practice" racing`,
  ran `cook` and `budget` and captured Play with the installed editor. The stock
  `p2cook racetrack sunspur-practice/project.p2proj` exited 0. The full driving and
  changed centre-line passes are pending.

Next are the RPG, top-down and first-person walkthrough expansions. Stock `new`, `cook`,
`budget` and installed-editor starts also passed for those three templates. Interactive
keyboard and Inspector steps remain pending unless explicitly recorded above.

## Round 2 (Claude takeover, 2026-12-18)

Rebased on `mercury/integration` (`0c56974`). Usage was nearly exhausted, so most content comes from the existing docs, headers and
sample sources; only cheap runs were repeated.

Ran with the built `build/Release/p2cook.exe`: `new`, `budget` and `cook` for gameplay and rpg; `new` and `budget` for firstperson,
platformer and racing (all exit 0); `budget` with a missing scene (exit 1, `error: Cannot open ...`). The budget figures printed in the
rpg, top-down, first-person, sound, check-budgets and vehicles pages are from those runs.

Examples: `website/pages/scripting-examples.md` has one example per call group. Its C blocks compiled as one file with MSVC 14.44
(`cl /std:c11 /W3 /Zs`, exit 0). The first attempt failed with four errors (missing `p2e/save.h`, `P2eShot.target`, `P2E_PATH_IDLE`,
`P2eQueryFilter`), fixed. They were syntax-checked only, not run in Play. `gcc` on this machine cannot find `stddef.h`.

`python tests/website_check.py` passes: 70 pages, 813 search entries, 131 API identifiers.

| Item | State |
|---|---|
| Walkthroughs rewritten | rpg 161 lines, top-down 116, menu-hud 117, save-load 107, first-person 99, model-animation 89, sound-music 95, import-assets 77, host-game 81, check-budgets 100, debug-crash 89. arena (157) and racing (152) were done earlier. **Eleven are below the 150-line request.** |
| scripting-reference | links to the new examples page; per-function signatures remain generated from the headers |
| editor-manual | added panel, menu, project-feature, scene-setting, shortcut and safety-net sections |
| New pages | scene-prefab-authoring, collision-navigation, ui-and-fonts, input-and-pads, particles-effects, cameras, ai-enemies, dialogue-quests-inventory, vehicles-tuning, streaming-big-levels, packaging-distribution, upgrading, profiling, complete-small-game, scripting-examples |
| Does not exist | Localisation (stated in ui-and-fonts), key rebinding (stated in input-and-pads), behaviour-tree or AI authoring tool (ai-enemies) |

Not done: no editor click-through, listening, remote-client, injected crash, upgrade or sector run was performed; each page's Verification
section says what was and was not run. The coin-dash game in `complete-small-game` was not built end to end. Remaining: bring the eleven
short walkthroughs to 150 lines with measured steps, run the editor interactively for screenshots, and have the coordinator reconcile the
save-format text with M-064.
