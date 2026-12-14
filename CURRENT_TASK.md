# Current task

**Milestone 8 (optimisation) in progress.** Milestone 7 is merged and passes in PCSX2.

Done and committed: format 5 (scene groups, streamed music, mesh LODs, spatial clusters, cached
transforms), the editor's LOD controls and loaded-data budget, benchmark scenes 10 and 11,
`p2e_pak_scene_textures`. The full emulator suite passed on format 5.

Running (see `docs/AGENT_COORDINATION.md`): T-010 (PS2 submission, VU1 batching) and T-011 (PS2
scene loading, texture residency, music streaming).

When they report:
1. Review, merge T-010 first, then T-011 (they overlap in `mesh_init` only).
2. With T-011: make the cooker's and budget's GS limit per scene (`p2e_pak_scene_textures`),
   and relax the 2D and texture benchmarks' expectations if they change.
3. Rebuild, run the emulator suite and `tools/benchmarks/run.mjs`; record before and after in
   `docs/BENCHMARKS.md` (Milestone 7 baseline: 09_entities 10.7 ms).
4. Update `KNOWN_ISSUES.md`, `docs/ROADMAP.md`, `DEVELOPMENT_STATUS.md`.

Needs the user:
1. A physical PS2 test: `node tools/hardware/package.mjs`, then its `CHECKLIST.md`. It includes
   the scripted sample with memory card saves (use a card you can afford to lose) and the
   benchmarks, whose `P2EPERF.TXT` files are the first console numbers and the first VU1 and GS
   evidence. The profile targets should be revised from them.
2. Play in PCSX2 with a pad and sound: create a sample project, then **Build and Run**.
3. Engine license choice (`docs/LICENSING.md`).
4. Permission to install build tools in WSL, to check a Linux build.

Scripted entity lookups (`p2e_find`, `p2e_has_tag`, trigger lookup) are still linear and not
yet measured.

Also open: named input actions (specification, shared input definitions).

Milestone 9 must include booting the ELF from MMCE (owner's request, 2026-12-14): `mmce0:` and
`mmce1:` in `runtime/ps2/ee/boot.c`, the `mmceman` IOP module (a PS2Build `world` package; record
its licence), and no clash with the pad and memory card drivers. PCSX2 is not known to emulate
MMCE, so expect to need the owner's hardware to verify it.

Next task ID: T-012.
