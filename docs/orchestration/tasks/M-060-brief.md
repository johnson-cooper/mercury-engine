# M-060, M-061, M-062 Editor authoring tools (P4)

Read `AGENTS.md`, `docs/orchestration/HANDOFF.md`, `docs/INTERFACE_CONTRACTS.md`, `editor/app/editor.hpp`,
`editor/app/inspector.cpp`, `editor/app/budget_panel.cpp`, `docs/EDITOR.md` (or the editor section of
the docs), `docs/MULTIPLAYER.md`, `tools/asset_cooker/cook.cpp` (navigation cook, collision, PAK
sections), `runtime/common/include/p2e/format.h`. Existing worker reports to learn the method:
`tasks/M-059-progress.md`, `tasks/M-057-progress.md`.

Do the three tasks in this order, one commit per task (plus progress commits), all in one branch.
Stop after each if the build or tests fail and fix it before going on. Each is an editor-side
authoring aid. None may change the PS2 runtime, the PAK format, the wire format or any contract.

## M-060 Material and animation inspector

In the editor, selecting a model or skinned entity shows: its materials (name, base colour, image,
whether the image is shared, vertex colours, the PS2 cost: images and bytes of GS memory they take,
from the existing budget model) and its animation clips (name, length, frame count, whether it loops,
the bone count and the per-frame cost the budget uses) with a play/pause/scrub preview in the Scene
view using the existing skin path. Warnings, in the Inspector and the PS2 Budget panel: a material
using more images than the target allows, an image over the size limit, a clip with a bone count over
the limit, and a clip never used by any entity or script. Only existing data and the existing budget
numbers are shown; do not invent costs. Editing is limited to what the document already stores (the
clip and the playback rate). Acceptance: unit tests (CTest) for the data collection and the warnings
with a small glTF fixture generated in the test, no copyrighted assets; the installed editor shows the
panel for a skinned sample (screenshot in the progress file, no address or user path in it).

## M-061 Collision and navigation tools

A Scene view overlay (toggle) that draws the cooked collision (static boxes/tiles, the walkable
heightfield or triangles as the project uses them) and the navigation grid from the same code the
cooker uses, so the picture is the cooked truth (reuse the cooker functions; do not re-implement). A
"Check" command lists: entities that start inside a wall, walkable regions the navigation grid cannot
reach from the spawn, a spawn with no floor, collision shapes over the bound, and the navigation grid
size against its limit. Clicking a result selects the entity or frames the location. A path probe: pick
two points and show the path or "no path" using the runtime path routine. Acceptance: CTest for the
check (fixtures: a sealed room, an unreachable island, an entity in a wall, a clean level) and for the
probe against the runtime routine; the installed editor shows the overlay on the arena sample
(screenshot, no address or user path).

## M-062 Network replication inspector

For a networked project (arena, co-op, racing), a panel that shows what the server replicates: per
entity kind the fields sent (from the snapshot format, read from the shared headers/tables rather than a
copy), the bytes per entity and per snapshot at 1 to the maximum players, the rate (Hz) and the
resulting bandwidth per client and for the server, compared with the budget in `docs/NETWORK_PROTOCOL.md`
(and the PS2 receive limits), with a warning when a configured value (players, entities, rate) exceeds
it. It reads the project's network settings the way the export (`p2cook export-server`) does, and can
show a live view from a running "Play with N clients" session if the stats line is available (bounded
reads, as `net_playtest*` does). Acceptance: CTest for the size computations against the real encoder
(encode a snapshot with the runtime codec and compare to the panel's number), for the warnings, and
for a project with no network game (the panel says so); the installed editor shows it for the arena and
racing samples (screenshot, no address or user path).

## For all three

Documentation: `docs/EDITOR` (or the existing editor guide), `docs/TUTORIALS`, README feature list,
`CHANGELOG.md` under a new "Unreleased" heading, and `website/` text (screenshots only if cheap). Keep
every capacity bounded with a failure path; no unbounded allocations in the editor loops that run per
frame. MSVC Release without warnings, CTest and ASan clean for any non-editor code you touch. No PCSX2
run is needed unless you touch `runtime/`; if you must, run only the targeted check for it and say so.

Rules: ownership `editor/app`, `tools/asset_cooker` (exposing shared functions only, no behaviour
change; cooked output must stay byte-identical, prove it with the existing determinism tests), `tests`,
`CMakeLists.txt`, the docs and website above. Do not edit the shared records or contracts; keep
`tasks/M-060-progress.md` in your branch, committed each step; it ends as your report with exact
commands and results and what is not proven. Never change the host's firewall or adapter settings;
never commit this computer's LAN address. Build with `--parallel 2`. Stop and report if free disk on
`E:` falls below 4 GB. If a task turns out larger than one session, finish M-060 and M-061 fully and
report M-062 as not started rather than leaving all three half done.
