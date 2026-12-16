# M-040 report: animation events, sockets, root motion (C18)

State: **finished**, ready for review. Branch `johnson-cooper/mercury-anim-extras`, base `f7e9334`.
Worker: Claude, `claude-sonnet-5-5`, effort high. Dated 2026-12-16.

## Commits

| Commit | What |
|---|---|
| `3f5ab23` | Runtime (events, sockets, root motion, loader checks), cooker, project format, PAK 11 and its fixtures |
| `75d4378` | CTest area `core.animation` |
| `c8f8100` | Editor: events list, root motion option, joint choice, still-view bind pose, gizmo, reparent and prefab handling; document test |
| `70d68f4` | PCSX2 check `tests/emulator/anim.mjs`, host runner `p2e_anim_dump`, suite step `animation` |
| `586e55e` | GAMEPLAY, ASSET_PIPELINE, TUTORIALS, TESTING, MEMORY_BUDGETS, BENCHMARKS |
| `ff54845` and this report | Progress record |

No code changed after `70d68f4`; the suite ran on `ff54845`.

## Results

| Check | Result |
|---|---|
| `cmake --build build --config Release` (MSVC) | No warnings outside `_deps` |
| `ctest --test-dir build -C Release` | 33/33 |
| ASan: `-DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF`, `ctest` | 30/30, no reports (the 3 editor tests are not built there; C5072 build notes only) |
| `python tests/fixtures/inspect_pak11.py` | PASS: 69,632 bytes, 34,816 resident, FNV `ec0a0a68591195f5` |
| `suite.ps1 -OutDir runtime/ps2/build/suite-m040 -Cook build\Release\p2cook.exe -Editor build\editor\Release\mercury-engine.exe` | **PASS, all 46 steps**; no `warning:` in any log |

Suite steps, each PASS: build-vu, build-ee, build-off, build-lean, vu_layout, scene-starter,
scene-vu, scene-ee, scene-profile-off, scene-alpha, scene-near, scene-rotate, scene-missing,
scene-corrupt, scene-platformer, scene-roundtrip, scene-restart, scene-dense, scene-transforms,
compare, compare-menu, indexed, walkthrough, boot, memory, profile, diag, dma, saves, gameplay,
combat, enemy, arena, dialogue, rpg, streaming, mixer, disc, mmce, saves-mmce, crash, recovery,
soak-short, skinning, animation, features. The script fixtures of dialogue, enemy, combat, arena
and rpg are built with the PS2 toolchain by those steps (needed because `P2eWorld` and
`P2eSkinState` grew). Logs: `runtime/ps2/build/suite-m040/logs` (untracked). The suite's other
work folders are removed.

### PCSX2 animation check (emulator figures, not hardware)

- 36 events, identical lines and the same steps on console and host; 0 dropped.
- Root motion, 600 steps: largest difference 2.4e-7 m. Attached matrices, 240 samples: 0.00011.
  The check's limits are 0.0005 and 0.001.
- Cost, 6 characters of 1,008 vertices; plain against 8 events and root motion each plus 16
  attached entities: fixed step 45 to 508 us, of which 318 us is the 16 joint poses (about 20 us
  each), clips advance 7 to 21 us, work a frame 8,793 to 9,257 us, no late frames in either.

### Default game ELF (`staged.yaml`, PS2Build GCC, `debug: true`), bytes

| Build | ELF file | stripped | text | data | bss |
|---|---:|---:|---:|---:|---:|
| Before (`f7e9334`) | 2,264,284 | 602,608 | 332,820 | 268,636 | 10,792,484 |
| After | 2,290,020 | 607,856 | 338,092 | 268,636 | 10,792,484 |
| `skinning` off, before | 2,213,100 | 595,952 | 326,260 | 268,636 | 10,397,156 |
| `skinning` off, after | 2,216,932 | 596,336 | 326,716 | 268,636 | 10,397,156 |

The `skinning`-off build links without any skinning or socket symbol and reserves nothing; its
456 bytes of text are the loader's checks of the two new sections.

## Choices where C18 is silent (for the coordinator to confirm or put in the contract)

1. **A behaviour change to C15:** a clip's position now moves in whole ticks of 1/60000 s, so
   that the EE (which rounds toward zero) and the host fire events in the same step. At 60 steps
   a second the speed is kept to 0.001; a speed below about 0.0005 holds the pose.
2. A joint's pose given to a child is rotation and position only: the armature or joint scale does
   not change the child's size.
3. A time-0 event is sent on the first step after a clip starts. Events are not queued in a scene
   without scripts. `e->value` is 0.
4. The root is joint 0; root motion on a skin with several root joints fails the cook.
5. Colliders are refused on entities below an attached one too.
6. More than 16 attached entities is a cooker blocker, like the other scene limits, rather than a
   thrown failure; so is a parent whose skin is itself refused (its children are not attached).
7. `p2e_skin_root_motion` returns 0 and zeroes `out` without a skin or the option. It gives world
   space, so a script can add it to the `position` of an entity without a parent.
8. The editor's stopped view puts attached entities on the bind pose (`P2eWorld.bind_pose`).
9. The culling sphere also covers root-held poses. Scene files stay version 1 with optional keys.

## Found, not fixed (predates this task)

**The Scene view's gizmo cannot be dragged, for any entity.** ImGuizmo's `CanActivate()` refuses
while any ImGui item is hovered or active, and the viewport's full-size `canvas` button
(`editor/viewport/viewport.cpp`, the `InvisibleButton` before `ImGuizmo::Manipulate`) always is.
A scripted `--drag` on an ordinary entity changed nothing. To check this task's frame math for
attached entities, that condition was removed temporarily in the fetched ImGuizmo source (not
committed, restored and rebuilt): an ordinary entity then moved, and an attached one moved within
its joint's frame with its gizmo ending where it was dragged. Worth its own task.

## Not done

- Hardware validation: pending, no console.
- The new inspector widgets were checked by screenshot (and Play, where the attached cube follows
  the hand), not by scripted clicks. Undo, save, reload, reparent and prefab handling of the new
  fields are tested at document level.
- README (still says PAK 10), CHANGELOG, website, contracts and the shared orchestration records:
  not mine to edit.

## How to check

```powershell
cmake --build build --config Release
ctest --test-dir build -C Release
python tests/fixtures/inspect_pak11.py
node tools/emulator/pcsx2-instance.mjs setup
node tests/emulator/anim.mjs build\Release\p2cook.exe build\Release\p2e_anim_dump.exe
powershell -NoProfile -ExecutionPolicy Bypass -File tests/emulator/suite.ps1 -OutDir <new folder> -Cook build\Release\p2cook.exe -Editor build\editor\Release\mercury-engine.exe
```
