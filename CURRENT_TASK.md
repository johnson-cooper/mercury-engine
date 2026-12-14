# Current task

**0.1.0 is released** (tag `v0.1.0`, `07abd3f`): Milestone 10 as far as desktop and PCSX2 can
take it. No task is open. The website deploys from `main`; a `v*` tag makes a draft release.

The released Windows ZIP was checked here (Play with scripts, About, Export). The Linux and macOS
archives have never been run on a desktop. GitHub's `macos-latest` runner was once never
assigned, so CI uses `macos-15`.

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
