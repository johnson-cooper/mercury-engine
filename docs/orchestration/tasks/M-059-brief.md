# M-059 Racing in the server export and the editor playtest

Read `AGENTS.md`, `docs/orchestration/HANDOFF.md`, `tasks/M-057-progress.md` and
`tasks/M-056-progress.md` (in `docs/orchestration/tasks/`), `tools/asset_cooker/server_export.cpp`,
`editor/app/net_playtest*.cpp`, `tools/netplay/racing_*.c*`, `docs/MULTIPLAYER.md` (hosting and
networked race sections), contract C25.

M-057 exports a dedicated server and plays with N clients for the arena and co-op games. Extend
both to the racing template (`netplay_racing_server`, `netplay_racing_desktop`): `p2cook
export-server` and the editor's export dialog detect a networked-race project and package its server
(PAK, commented `server.cfg` with the racing keys `ai`, `grace` and the lifecycle keys, README); Play
with N clients (2 to 4) starts the racing server and clients and shows the server's stats line.

Acceptance: CTest cases for the export (contents, deterministic, no absolute paths or addresses,
refusal for a project with no network game) and for the profile detection, like M-057's; the
installed editor seats two, three and four racing clients (as M-057 did for the arena; commands in
`tasks/M-057-progress.md`); docs (MULTIPLAYER hosting section, TUTORIALS) updated; a website
screenshot only if the existing method makes it cheap, and free of any address. MSVC Release
without warnings, CTest and ASan clean. No PCSX2 run needed (nothing on the console changes).

Rules: ownership `tools/asset_cooker/` export parts, `editor/app`, `tools/netplay` (only what export
needs), `tests`, `CMakeLists.txt`, the docs above, `website/`. Do not edit the shared records or
contracts; keep `tasks/M-059-progress.md` in your branch, committed each step; it ends as your report
with exact commands and results and what is not proven. Never change the host's firewall or adapter
settings; never commit this computer's LAN address. Build with `--parallel 2` (the host runs short
of memory when builds overlap). Stop and report if free disk on `E:` falls below 4 GB.
