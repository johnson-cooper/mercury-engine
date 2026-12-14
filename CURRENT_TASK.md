# Current task

No worker task is open. **Milestone 8 (optimisation) is merged and passes in PCSX2**; T-010 and
T-011 are closed. Results: `docs/BENCHMARKS.md`; limits: `KNOWN_ISSUES.md`.

Next engineering: Milestone 9, export and distribution: ELF export, packaged archives, ISO
export where it can be validated, USB deployment, editor packages per platform, CI release
builds, beginner documentation, and booting from MMCE (below).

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
