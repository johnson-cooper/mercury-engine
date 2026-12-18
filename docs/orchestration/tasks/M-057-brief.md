# M-057 Server export and multi-client playtest

Read `AGENTS.md`, `MERCURY_ENGINE_MASTER_PROMPT.md` (multiplayer, editor and export paragraphs),
`docs/MULTIPLAYER.md`, `docs/NETWORK_PROTOCOL.md`, `docs/EDITOR_ARCHITECTURE.md`,
`docs/TESTING.md`, contracts C14, C23, C24 in `docs/INTERFACE_CONTRACTS.md`, `tools/netplay/`
(the arena, co-op servers and their `--config` file from M-055), `tools/asset_cooker/` (export,
`p2cook`), `editor/app`, records R-074 and R-076 and D-039.

Goal: a project author gets a dedicated server from the tools, and can test a networked game with
several clients from the editor, without a command line.

## Acceptance

1. **Server export**: `p2cook` (and the editor's export dialog) writes a dedicated-server
   package for a project, separate from the game export: the server executable for the host (the
   project's game profile decides which: arena, co-op, racing if M-056 is merged by then), the
   project's PAK, a commented `server.cfg` (the M-055 keys, safe defaults), a README with
   how to run it and open its port, and nothing else. No credentials, no paths of the author's
   machine, no address in the package. A project with no network game gets a clear refusal.
2. **Playtest from the editor**: a Play menu item "Play with N clients" (2 to 4) that cooks, starts
   the server and N desktop clients as child processes under the editor's control (output
   captured to a panel or log; Stop kills exactly those processes and no others), and shows
   the server's state (lobby state, players, tick time) from the server's own log or stats line.
   Local only: the server listens on 127.0.0.1 unless the author types an address. The editor
   changes no host setting (firewall, adapter).
3. **Bounded and safe**: child processes are the ones the editor started, by handle; a crash of a
   client does not take the editor down; a second Play press while running is handled; log
   capture is size-capped.
4. **Tests**: CTest for the export (contents, refusal, no absolute paths, deterministic) and for
   the child-process manager where it can be tested without a window; a scripted editor run if
   the editor has a test mode (look for how existing editor tests drive it); ASan on what builds
   with it. MSVC Release without warnings. No PCSX2 run is required (nothing on the console
   changes); run `P2E_NETWORK_ONLY=lobby tests/emulator/network.mjs` once if you touch anything in
   `runtime/net`, `runtime/ps2/net` or staging.
5. **Docs**: `docs/MULTIPLAYER.md` (hosting), `docs/TUTORIALS.md` (a short tutorial), the README
   and the website's relevant page, with a screenshot of the editor's panel if the editor can be
   captured (look at how existing website screenshots are made; keep them free of this
   computer's address).

## Rules

- Ownership: `tools/asset_cooker/` export parts, `editor/app`, `tools/netplay` (only what export
  needs), `tests`, `CMakeLists.txt`, the docs above, `website/`. Do not edit the shared records
  or contracts; put proposed text in your progress file.
- Do not change the arena, co-op or racing protocol or the PS2 runtime. If you need to, stop and
  report.
- Never change host firewall or adapter settings; never commit this machine's LAN address.
- Use only this worktree's private PCSX2 if you use one (`node tools/emulator/pcsx2-instance.mjs`),
  never the shared one, never ports 21512 or 28011, never kill by name.
- Stop and report if free disk on `E:` falls below 4 GB.
- Keep `tasks/M-057-progress.md` in your branch, committed with each step: done, next,
  uncommitted, how to check. It ends as your report: commit list, exact commands, actual
  results, what was not run, what is not proven.
