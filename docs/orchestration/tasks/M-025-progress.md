# M-025 independent review of M-009 (two 2D actors)

Reviewer: Claude (`claude-sonnet-5-5`, effort high). Date: 2026-12-15.

## Pin and scope

- Candidate `33856d9b754ea12370bc34efeb3ba2a8b2747657`, base `257ff0231d243cc72c37a60d3de1afdde498cac6`.
- Read: the M-009 brief and progress file, the C3/C5 section of `INTERFACE_CONTRACTS.md`,
  the runtime diff, `test_actors.cpp`, and the save, scene, script, render and pad paths it touches.
- No engine, test or shared-record files edited. No PCSX2, WSL, full build or PS2Build.
  Host results only; hardware validation is pending.

## Disposition

**Accept for integration. No blocking runtime defect found.** Finding 1 is closed by the
follow-up fixtures below. Finding 2 is still open. Finding 6 came out of the follow-up.

## Findings

**1. Closed. Medium, test coverage: at `33856d9` the fixture passes with real behaviour removed.**
`test_actors.cpp` was rebuilt against 23 one-line mutations of `world.c`. The unmodified
control passed. 7 mutants failed it and 16 passed it:

| Removed or changed, fixture still passes | Untested behaviour |
|---|---|
| `p2e_enabled` guard on slot 1 | A despawned secondary keeps simulating |
| `if (active \|\| actors)` reduced to `if (active)`; slot 1 gated on `active` | Secondary with a disabled or despawned primary |
| `next_scene` check in bind | Bind while a scene switch is pending |
| Slot 0 history taken from `previous_buttons` | Primary edges after a bind later than tick 0 |
| Eligibility: rotation, script, camera follow, child, screen space, mover, collider, spin, animation, tilemap | Binding an ineligible entity |
| `left_y` range check | That axis accepted out of range |

Caught: jump sound kept, stale-history check, `next_scene` check in step, trigger, text,
enabled and root rules. For the eligibility rows, no fixture entity is rejected by that rule
alone. Add one entity per rule, and disabled-primary and despawned-secondary steps.
The runtime behaves correctly in the cases probed below.

**2. Medium, records: `M-009-progress.md` has no final results.** It ends at "Next finish the
final traces, plain CTest, staged PS2Build and sanitizer checks". The evidence exists only in
ignored `build/` of the `mercury-actors` worktree. Copy the results below into
`TEST_RESULTS.md` before marking M-009 done.

**3. Low: a second bind without `world_init` is accepted** and takes the secondary's current
position as its new spawn (probe: (160,337) to (226.7,200)). It also resets `tick` and the
secondary state. A rebind over a hazard would respawn into it repeatedly (from the code, not
run). The header says to bind once per `world_init`; nothing enforces it.

**4. Low: stale-set detection rests on `previous_buttons` alone.** After a restart, one legacy
`p2e_world_update` with matching buttons lets the old set step again, returning `P2E_OK` with
the old tick and secondary state. The header forbids that interleaving, so this is a limit of
the guard, not a contract breach.

**5. Note for C5 consumers: one missing command re-presses held buttons.** Held CROSS, a tick
with no command, then held CROSS gives a new press both times. This follows the contract
("a missing command is neutral"). A network layer that loses packets will see repeated
jumps, uses and saves unless it decides how to fill gaps before calling the step.

**6. Low: a second entity with a static box collider binds.** A canvas-plane bare root with
`collider.box` and nothing that moves it is accepted. The cooker bakes such a collider into the
static triangles (`cook.cpp`, "moving colliders are boxes"), so `P2E_SEC_COLLIDER` has no record
for the runtime to reject. Binding it moves the entity and leaves the baked box where it was
authored. The 2D controller does not query 3D collision, so movement is unaffected, and it needs
a project with the 3D feature on. `actors.h` promises an entity "without gameplay components";
either narrow that wording to moving colliders or reject it when authoring. The fixture does not
assert this case either way.

## Checked, no defect

- **Ownership:** slot 1 issues no sounds or triggers and does not move the camera, spawn,
  variables or saves. Stable ID and scene asset ID are recorded at bind.
- **Controller equivalence:** slot 1 matched the legacy primary (position, vertical velocity,
  grounded, coyote, jump buffer) for 160,000 ticks over 40 seeds with 507 respawns, in a
  platformer copy with triggers removed. 0 divergences.
- **Validation before mutation:** a rejected batch keeps the next press edge; code checks all
  commands before writing any slot.
- **Save and load:** after a successful load the step and bind are rejected, the old set stays
  rejected after `world_init`, and a new bind with CROSS held gives no press in either slot.
- **Despawn:** a despawned secondary does not move; with the primary despawned the secondary
  moves and its matrix follows.
- **Binding:** a plain, in-plane rotated or mirrored leaf binds; a parent of another entity,
  a scripted entity and the camera target are rejected.
- **Fades and scene transitions:** read in code and covered by the fixture; slot 1 freezes
  with the primary.
- **Platform axes:** PS2 `stick()` and the editor's `axis()` stay within -1..1, so the new
  range check does not reject their input. Read in code.

## Claims checked against artifacts

Artifacts are in `../mercury-actors/build/`.

| Claim | Result |
|---|---|
| Legacy trace parity | `before.txt`, `after.txt`, `final.txt` identical (SHA-256 `93138f57...`, 12,850 hash lines); `*-head.txt` identical (`3787a91e...`, 2,016) |
| Plain CTest | `plain-ctest.log`: 22 of 22 passed |
| ASan actor run | `asan-actors.log`: all checks passed; `asan-build.log` shows ASan was on |
| PS2Build | `ps2-final/build.log` links `bin/game.elf`; 42 compile commands, `world.o` and `player2d.o` present; staged `common/` matches the candidate (`actors.h` differs in line endings only) |
| Sizes | Reproduced: set 168, command 28, host `P2eWorld` 1,256, fixture arena 3,696 bytes. EE sizes not measured |
| Default arena unchanged | `p2e_world_memory` and `P2eWorld` are not changed by the diff. The golden 3,984-byte figure was not remeasured |

Independent parity check: the base and candidate runtimes were each built from source and
driven by `p2e_world_update` for 30,000 ticks in the platformer, first-person, gameplay and
benchmark sample projects. All four combined state hashes were identical, as were sound and
collectible counts. No scripts were bound and no scene changed in this run; the recorded
traces cover those.

| Project | Hash (same build only) |
|---|---|
| platformer | `147358c1baaa1843` |
| firstperson | `596ae780ba137373` |
| gameplay | `d043694456045531` |
| benchmark | `bb68561541760ae5` |

## Reproduction

Scripts for the first review are in ignored `build/m025/` of this worktree (`run.py`, `probe.cpp`, `parity.cpp`,
`main_actors.cpp`, and `base/` holding `git show 257ff02:runtime/common/...`). They compile
the runtime with MSVC `/O2 /MD` from `vcvars64.bat`, link a `p2e_cooker.lib` (the cooker is
unchanged by M-009; the first review used the one in `../mercury-actors/build/Release`, `run.py`
now uses `build/host/Release`) and take
JSON headers from `../ps2game-engine/build/_deps/json-src/include`.

```powershell
python -I build/m025/run.py probe     # findings 3-5 and "Checked, no defect"
python -I build/m025/run.py mutants   # finding 1
python -I build/m025/run.py parity    # base against candidate
```

All three ran to completion; the probe, the control and both parity builds reported
`all checks passed`. `vcvars64.bat` prints a harmless `vswhere.exe` not-found message.

## Follow-up: fixtures for finding 1 (task_1a9c554f7af4)

Changed `tests/unit/core/test_actors.cpp` only. No engine source changed.

- `eligibility`: one scene with an entity per rule, each an accepted entity plus the one thing
  the rule refuses, with three accepted controls (bare 2D, world sprite, bare 3D on the plane).
- `absent`: a scene without scripts, so nothing else recomputes matrices. Despawned secondary,
  despawned primary (moving secondary and its matrix, rebind rejected) and bind with a scene
  switch pending.
- `lateBind`: 60 legacy updates before the first bind, with nothing held and with SQUARE held.
- `commands`: each of the four axes rejected at -1.1, 1.1 and NaN, and accepted at -1 and 1.

The collider rule needs a crafted PAK. Only moving colliders reach the runtime, and whatever
moves one (mover, spin, keyframes, script, moving parent) is refused by another rule. The
fixture cooks a collider on a spinning carrier, retargets that record to a bare entity and
reopens the PAK with `p2e_pak_open`, which accepts it. So the runtime rule is tested, but no
cooker output can reach it on its own.

```powershell
& $cm --build build/host --config Release --parallel 1 --target p2e_tests
build/host/Release/p2e_tests.exe actors
python -I build/m025/run.py mutants
```

`$cm` is `C:\Program Files\CMake\bin\cmake.exe`; `build/host` was configured with
`-DP2E_BUILD_EDITOR=OFF` and the three `FETCHCONTENT_SOURCE_DIR_*` paths under
`../ps2game-engine/build/_deps`. MSVC Release: the build had no warnings and the actors area
reported `all checks passed` (set 168, command 28, world 1256, arena 3696 bytes). Only the
actors area was run; no other area, CTest, ASan or PS2Build.

**Mutants: 23 of 23 now caught, none survive.** The unmodified control passes. Each eligibility
mutant fails only its own rule's entity (the rotation mutant fails the pitch and yaw entities).
Four extra mutants outside the original 23, removing the camera, mesh, depth and depth-scale
rules, are also caught.

`node tools/orchestration/check.mjs` reports OUT OF SYNC at the candidate: WORKERS.md does not
list the `mercury-actors`, `mercury-actors-review` or `mercury-save-v2` worktrees, and the
records are synced at `bd8ae5d`. Left for the coordinator.
