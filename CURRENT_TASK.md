# Current task

**Release 0.1.0 (Milestone 10).** No worker task is open; T-013 is merged.

Done: the emulator suite (34/34) and the first push to `main` of
github.com/johnson-cooper/mercury-engine (authorized by the owner), with Pages and CI passing.
Then, at the owner's request: the setup window that installs missing tools when asked, and
TinyCC shipped with the editor instead of requiring CMake, a C compiler or Python.

In order:
1. Push that work and see CI pass, above all the Linux build of TinyCC, never run locally.
2. Tag `v0.1.0`; check the draft release the workflow makes, write its notes, publish it.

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
