# M-063 Large user documentation: guides, walkthroughs and reference for the website

The user asked: "update the website to have an insane amount of information on how to use the
mercury engine, including documentation, walkthroughs and guides." Make the published site (built by
`tools/website/build.py` from `website/` and `docs/`) a complete manual. Read `AGENTS.md`,
`docs/orchestration/HANDOFF.md`, `tools/website/build.py`, `website/pages/*`, `website/home.html`,
`docs/GETTING_STARTED.md`, `docs/TUTORIALS.md`, `docs/GAMEPLAY.md`, `docs/GENRE_SUPPORT.md`,
`docs/MULTIPLAYER.md`, `docs/BUDGET_TOOLS.md`, `docs/PLATFORMS_AND_TIPS.md`, `KNOWN_ISSUES.md`,
`DEVELOPMENT_STATUS.md`, `CHANGELOG.md`, `README.md`, and the public headers under `runtime/*/include`.

## Rules for the content

- **Everything must be true and checked.** Take facts from the code, the editor and the existing docs.
  Run every command, script snippet and walkthrough step you write (the installed editor, `p2cook`, the
  samples, the desktop runners, the PS2Build/PCSX2 steps where they apply) and fix the text to match what
  actually happens. Never invent a feature, option, key, number or result. Where something is untested on a
  console say "tested in the PCSX2 emulator only; not yet run on a console". Where a thing does not exist
  say so, do not paper over it. Keep KNOWN_ISSUES honest links.
- Plain language for beginners first, then depth. Every page: what it is for, prerequisites, numbered steps
  with expected results, common mistakes, where to go next. Use the existing page style.
- No copyrighted assets, no Sony material, no addresses (LAN IPs, user names, paths like `C:\Users\...`) in
  text or screenshots. New screenshots only from the installed editor, cropped to the app, free of
  addresses; reuse existing ones where they fit.
- Keep end-user dependencies minimal (only PS2Build and PCSX2 beyond the engine download).

## Scope (do in this priority order, commit after each group, keep going while the limit allows)

1. **Walkthroughs** (website/pages/): one complete, tested walkthrough per template and genre the engine
   ships: 2D platformer, top-down, 3D level, first-person arena, racing, RPG/co-op, plus: add a model and
   animation, build a menu/HUD, save and load, music and sound, import your own assets, make a networked
   game and host a server (export, `server.cfg`, ports, Play with N clients, hostile-network notes, the
   replication inspector), play on a console, debug a crash report, stay within the PS2 budgets.
2. **Editor manual**: every panel, menu, shortcut, gizmo, setting and the new authoring tools (material and
   animation inspector, collision and navigation tools, replication inspector), the Scene view controls,
   build and run, export, layouts, extensions, the setup assistant.
3. **Scripting reference**: the script language/API as it really is (read the headers and the cooker/compiler
   sources): every function and event with signature, meaning, limits and a short example, grouped by area
   (input, physics/collision, entities, audio, UI, save, network, math, navigation). Prefer generating
   the tables from the headers with a small script in `tools/website/` (stdlib only) so they cannot drift;
   if generated, the generator runs inside `build.py` or has a check that fails when output is stale.
4. **Command-line and file-format reference**: `p2cook` (every command, flag, exit code), project file,
   scene file, PAK sections at user level (not a redesign of docs/INTERFACE_CONTRACTS.md; link it),
   `server.cfg` keys, environment variables.
5. **Guides**: performance and budgets on the PS2 (what the numbers mean, how to read the budget panel,
   texture/geometry/audio/memory rules of thumb taken from MEMORY_BUDGETS and BENCHMARKS), asset import
   rules, design patterns / cookbook (20 or more short recipes), networking concepts for game makers,
   FAQ, troubleshooting by symptom, glossary, a "what works today and what is untested" page generated from
   or checked against DEVELOPMENT_STATUS.md, release notes page from CHANGELOG.
6. **Site**: update `NAVIGATION` in `tools/website/build.py` (sections, ordering), a landing page that routes
   beginners and programmers, previous/next links, a table of contents per page if cheap, and a client-side
   search over page titles and headings with a small generated JSON index and vanilla JS (no external
   library, no network requests). It must work offline from the built folder.

## Acceptance

- `python tools/website/build.py` succeeds and fails on any broken link or picture (the existing check
  stays); output viewed in a browser (use the Orca browser or a screenshot of two or three pages and the
  search) with no broken layout; at least 20 new pages in total, and the scripting reference covering every
  public script function.
- A test (CTest or a script run by CI) that builds the site and checks: every NAVIGATION source exists, no
  broken links, no `C:\Users`, no private/LAN address patterns, no TODO/lorem text, and that every public
  script function in the headers appears in the reference.
- Every walkthrough has a "Verified with" line naming the build (0.4.0 or the commit) and what was run,
  with the console state worded as above. `docs/orchestration/tasks/M-063-progress.md` lists each page
  and how it was verified, and what could not be verified.
- Changelog "Unreleased" entry; README links the new sections. Do not edit the shared records or
  contracts. No change to runtime, PAK or protocol.

Rules: ownership `website/`, `docs/` user documents (not `docs/orchestration`, not INTERFACE_CONTRACTS),
`tools/website/`, `tests` (site test only), `CHANGELOG.md`, `README.md`, `.github/workflows/ci.yml` only
if the site test needs a step. Keep `tasks/M-063-progress.md` in your branch, committed each step; it ends
as your report with exact commands and results and what is not proven. Never change the host's firewall or
adapter settings. Build with `--parallel 2`. Stop and report if free disk on `E:` falls below 4 GB. If you
run short of usage, commit what is finished and say in the progress file what is next.
