# Current task

No worker task is open. **Milestone 9 (export and distribution) is merged**, tested on Windows
and in PCSX2 only; T-012 is closed. What it does not cover is in `docs/ROADMAP.md` and
`KNOWN_ISSUES.md`.

Next engineering: Milestone 10, production readiness: long-duration stability, leaks, hardware
compatibility, documentation, editor polish, error recovery, **plugin or extension APIs** (asked
about by the owner, 2026-12-14; kept in this milestone), project migration and performance
regression checks.

Needs the user:
1. A physical PS2 test: `node tools/hardware/package.mjs`, then its `CHECKLIST.md` (USB, card,
   MMCE, disc, saves, music, benchmarks). It produces the first console numbers.
2. Permission to push, so the CI workflow can run for the first time.
3. Permission to install build tools in WSL, to check a Linux build. macOS needs a Mac.
4. Engine license choice (`docs/LICENSING.md`), before any release.
5. Play in PCSX2 with a pad and sound.

Scripted entity lookups (`p2e_find`, `p2e_has_tag`, trigger lookup) are still linear and not
yet measured. Also open: named input actions (specification, shared input definitions).

Next task ID: T-013.
