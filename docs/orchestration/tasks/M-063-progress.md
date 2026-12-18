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
