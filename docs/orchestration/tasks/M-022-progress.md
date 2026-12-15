# M-022 independent world split review

Reviewed M-008 candidate `d34967d00db454ae60c88966bf49478185512cf5` against
`bdd764e95f4a4825566c4f326c54adbd7b17666e`. The intervening checkpoint `2225c68`
contains only the worker's baseline report. This review branch started at `910d6f2`.

## Findings

No blocking source findings. Reassembled the baseline `world.c` in memory from the
three candidate C files and `internal.h`. Restoring the original ordering of the moved
controller and rendering blocks, the `player_of` definition, and the private controller
names and linkage reproduced all 957 lines exactly after line-ending normalization.

- Rendering keeps the public `p2e_world_draw` and `p2e_scene_environment` definitions.
  The 3D pass still selects the override or first usable visible camera and submits opaque
  meshes followed by sorted blended meshes within the same limit. Frustum and LOD tests,
  the cull count, cooked 2D item order, clipping and batching, text and sprite handling,
  and the final fade quad all move intact to `render.c`.
- The 2D controller keeps its input precedence, jump timing, one-way and solid tile tests,
  hazard and out-of-bounds respawns, sound enqueue and animation state. The internal
  `p2e_player2d_update` and `p2e_player2d_respawn` replace the two file-local functions.
  The lookup and visibility test, 2D-first dispatch, public hurt and checkpoint paths,
  and first-person initialization, update and respawn calls keep their prior behavior.
- Scene initialization keeps arena sizing and layout, start state, transforms, first-person
  setup and camera order. The tick keeps input and fade handling, spins, movers, animation,
  transforms and script starts, then controller, transforms, triggers and transforms again.
  Script updates and their transform pass still precede the camera and prior-button update.
  Platform callers, public headers, cooker and loader code, and cooked layouts and fixtures
  are identical in Git. The golden test checks cooked structure and stable IDs, and the
  headless test checks the baked PAK 6 content hash.
- The owning `2D gameplay` paragraph in `docs/INTERFACE_CONTRACTS.md` still places tile
  collision, the 2D controller, sprite animation and text layout in `world.c`. Update
  the source attribution when integrating under coordinator ownership.

## Source manifests

`CMakeLists.txt` lists both extracted files in `p2e_runtime`, and the generated MSVC
`p2e_runtime.vcxproj` contains both. The editor links that runtime through `p2e_document`
and `p2e_cooker`. Its PS2 export stages all common `.c` and `.h` files and derives its
manifest from `runtime/ps2/staged.yaml`. The `common/src/*.c` glob survives profile
generation in `tools/asset_cooker/staging.cpp`. The in-tree `runtime/ps2/ps2.yaml` and
`runtime/ps2/diag.yaml` both include `../common/src/*.c`.

`ps2build validate` passed on the worker's staged `build/gcc/compile_commands.json`
files under `ps2-before` and `ps2-after`, with 40 and 42 entries respectively.
I matched their common sources and staged manifests to the reviewed Git revisions,
checked all common object files exist, and checked both ELF link outputs. The candidate
contains `render.o` and `player2d.o`. PS2Build's EE `size` utility confirmed 294,620 to
294,916 bytes of text (+296), with data and BSS unchanged. This is linked size evidence.

## R-034 replay evidence

Compared the retained MSVC Release artifacts in `../mercury-world-split/build/`. In
`trace.cpp` and `head.cpp`, each print follows the existing `stateHash` capture. Apart
from the print and a terminal blank line, these copies match the tracked tests. Checked
every record's fill and 1-based index, plus the final successful check message. Both
complete before/after log pairs also passed `fc.exe /b`.

| Scenario | Steps per arena fill | Total across `0x00` and `0xA5` |
|---|---:|---:|
| Platformer replay | 3,200 | 6,400 |
| First-person replay | 3,225 | 6,450 |
| Scripted golden replay | 1,008 | 2,016 |
| Total | 7,433 | 14,866 |

The hashes cover captured post-step state, including entities, matrices, visibility,
player state, active sound and script queues, timers, animation, mesh spheres, game
variables and scene/fade fields. The platformer and first-person tests bind no behaviors.
The golden test binds the fixture scripts and visits yard, hall and yard in order. It
services saves with a null storage backend. Named replays do not exercise the 2D top-down
controller, and the logged steps do not establish branch coverage of one-way landings,
hazard and fall respawns or other controller edge cases. The separate platformer test
directly checks one-way collision and spike respawn.

The hashes omit transform caches such as cluster boxes and game save request, status and
cooldown fields. They also omit renderer callback arguments, submission order, and pixels.
The headless test separately asserts a few draw counts from stub callbacks in the yard
and hall. The scale test checks mesh and LOD selection against a reference from host view
overrides. Exact draw output, PS2 backend behavior, streamed I/O, real storage and audio
playback, and platform input pacing sit outside the replay comparison.

## Local checks and handoff

- `git diff --check bdd764e d34967d` passed. An exit-code diff over `runtime/common/include`,
  `runtime/ps2`, `tools/asset_cooker`, `editor`, `runtime/scripts` and `tests` was empty.
- `python build/m022-check.py` checked reassembly, instrumentation, record order and
  manifest artifacts. The ad hoc verifier and temporary files are in ignored `build/`.
  See [the M-008 brief](M-008-brief.md) for the task scope and
  `git show d34967d:docs/orchestration/tasks/M-008-progress.md` for the worker's exact
  build and instrumentation commands. The retained full host logs report 21/21 per side.
- Re-ran seven focused tests from the worker's uninstrumented candidate build. All seven
  passed in 17.28 seconds. The `TEMP` and `TMP` environment variables pointed at this
  review's `build/m022-tmp`.

  ```powershell
  & 'C:\Program Files\CMake\bin\ctest.exe' --test-dir ../mercury-world-split/build -C Release --output-on-failure -R '^(core\.(platformer|firstperson|golden|replay|gameplay|scale)|headless)$'
  ```

- `node tools/orchestration/check.mjs` initially flagged the missing review branch and
  worktree entries in `WORKERS.md`. Integration recorded them at `be70247`. The same
  read-only check passed on integration at `2c33a81`. This report is the sole tracked edit.

The coordinator's editor build and private PCSX2 regression and render comparison remain
pending. This review reused the existing Windows and staged PS2 build outputs and ran no
WSL, PCSX2, or console tests. Retail hardware validation remains pending.
