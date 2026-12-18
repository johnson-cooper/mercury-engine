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
