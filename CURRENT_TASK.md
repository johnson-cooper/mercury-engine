# Current task

**General-purpose engine, phase P0** (specification: `MERCURY_ENGINE_MASTER_PROMPT.md`), on
`mercury/integration`; nothing pushed. Done: M-001 to M-005 (plan, PS2 frame series and
diagnostic program, regression fixtures, feature list, PS2 builds that leave disabled features
out). Next: `docs/NETWORK_PROTOCOL.md` (contract, Claude), then M-006 (packet codec and
loopback). No worker is running. One worker at a time while `C:` is this tight. Plan: `docs/MERCURY_ROADMAP.md`; tasks:
`docs/AGENT_COORDINATION.md`.

0.1.0 is released (tag `v0.1.0`, `07abd3f`). The released Windows ZIP was checked here (Play
with scripts, About, Export). The Linux and macOS archives have never been run on a desktop.
GitHub's `macos-latest` runner was once never assigned, so CI uses `macos-15`.

Needs the user:
0. Give `C:` more room (it fell to 0.2 GB while two agents built): close heavy programs, or move
   the page file to `E:`.
1. A physical PS2 test: `node tools/hardware/package.mjs`, then its `CHECKLIST.md`, starting with
   `P2EDIAG`. It produces the first console numbers.
2. Play in PCSX2 with a pad and sound.
3. Try the macOS and Linux downloads on real desktops.
4. Repair the WSL Ubuntu distro: a full C: drive during a build left it mounted read-only
   (free space, `wsl --shutdown`, or a filesystem check: https://aka.ms/wsldiskmountrecovery).

Open engineering: scripted entity lookups (`p2e_find`, `p2e_has_tag`, trigger lookup) are linear
and not measured; named input actions (specification, shared input definitions).

Next task ID: M-007 (0.1.0 used T-000 to T-013).
