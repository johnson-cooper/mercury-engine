# Current task

**Release 0.1.0 (Milestone 10).** No worker task is open; T-013 is merged.

In order:
1. Combined emulator suite on the merged tree (includes crash, recovery and a short soak).
2. Rebuild, unit tests and a commit of the license changes.
3. Push `ps2game-engine` to `main` of github.com/johnson-cooper/mercury-engine (authorized by
   the owner), enable GitHub Pages from Actions, fix what CI reports.
4. Tag `v0.1.0`; check the draft release the workflow makes, write its notes, publish it.

Needs the user:
1. A physical PS2 test: `node tools/hardware/package.mjs`, then its `CHECKLIST.md` (USB, card,
   MMCE, disc, saves, music, benchmarks). It produces the first console numbers.
2. Play in PCSX2 with a pad and sound.
3. Try the macOS and Linux downloads on real desktops.
4. Repair the WSL Ubuntu distro: a full C: drive during a build left it mounted read-only
   (free space, `wsl --shutdown`, or a filesystem check: https://aka.ms/wsldiskmountrecovery).

Open engineering: scripted entity lookups (`p2e_find`, `p2e_has_tag`, trigger lookup) are linear
and not measured; named input actions (specification, shared input definitions).

Next task ID: T-014.
