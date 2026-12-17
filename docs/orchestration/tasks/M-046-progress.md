# M-046 progress and report

Base: `ee5241d`. Branch: `johnson-cooper/mercury-vehicles`. Agent: Claude (claude-sonnet-5-5, effort high).

## Commits
- `328f5b8` vehicle movement, PAK 14, the `vehicles` feature, loader and cooker checks, fixtures.
- `dc2a263` track and race rules.
- `b96d3b3` chase camera.
- `5be5c7e` computer driver.
- `2bbb75f` editor.
- `7d1e4b8` PCSX2 race check, `p2e_race_dump`, documentation, turn radii worked out once.
- `32801dd` Play's key hint says how to drive.

## State
Finished. The full suite passed on the code of `32801dd`; later commits change only documentation.

## Uncommitted
Nothing.

## Choices where C22 is silent or has limits
- A track needs at least 3 points and 2 checkpoints. An incomplete track is a cook blocker and no
  track is cooked. Gates are 4 m above and below their point.
- Brake wins over throttle. Negative throttle and brake count as zero. Gravity is 20 m/s².
- Ground is a surface with normal y of 0.6 or more (about 53 degrees). Curbs up to about 0.4 of
  the radius are climbed.
- No jumps (a car leaving a ramp falls), no rolling down slopes, no suspension or tyres.
- The computer driver does not avoid obstacles or other cars. A block on the racing line can
  stop it for good. It turns back for a checkpoint it has just missed (an addition), and finished
  cars keep rolling at half speed.
- A vehicle in an unloaded or disabled sector stands still, computer drivers included, keeps its
  race state and carries on when the sector returns. Keep racing cars out of sectors.
- A car that falls more than 50 m below where it was authored is put back on the track, or on its
  authored pose in a scene without one.
- The track is read when the scene starts.

## Results

Desktop (MSVC 14.44):
- Release build of all targets: no warnings. CTest Release: 39/39 passed (on `32801dd`).
- ASan (`build/asan`, on `7d1e4b8`; later commits change only an editor label): CTest 39/39
  passed, no AddressSanitizer reports. That tree prints C5072 and LNK4302 (no debug information).
  A first ASan run without the runtime DLL on `PATH` failed to start and showed a Windows
  dialog; it counts for nothing.
- `inspect_pak14.py`: golden PAK 14 is 69632 bytes, FNV `165776b9945e3ce4`.
- Keyboard driving in Play: checked by screenshot with a temporary key-state override in
  `play.cpp` (forward, left, right, reverse moved the car), then reverted. No automated test
  presses keys, and a physical pad was not tried.

PCSX2 (`tests/emulator/vehicles.mjs`, emulator figures, not hardware):
- 8 computer cars, 2 laps: same finishing order and lap counts as desktop; lap times within 0.13%
  (one step in 743). Picture against the editor: mean 2.07, 3.12% of pixels over 24. No late
  frame. Screenshots looked at.
- 8 vehicles: 406 µs a frame (work 620 µs and update 456 µs, against 239 µs and 50 µs without),
  from the suite run. An earlier run measured 423 µs.

PCSX2 full suite (`suite.ps1 -OutDir runtime/ps2/build/suite-m046`, exit 0, every step PASS):
build-vu, build-ee, build-off, build-lean, vu_layout, scene-starter, scene-vu, scene-ee,
scene-profile-off, scene-alpha, scene-near, scene-rotate, scene-missing, scene-corrupt,
scene-platformer, scene-roundtrip, scene-restart, scene-dense, scene-transforms, compare,
compare-menu, indexed, atlas, sectors, effects, vehicles, walkthrough, boot, memory, profile, diag,
dma, saves, gameplay, combat, enemy, arena, dialogue, rpg, streaming, mixer, disc, mmce,
saves-mmce, crash, recovery, soak-short, skinning, animation, features.
Its vehicle screenshots (grid beside the editor's, the chase camera mid-race, the Scene view's
gates) were looked at.

Default game ELF (runtime template, gcc):

| | elf | stripped | text | rodata | bss |
|---|---|---|---|---|---|
| Before (`ee5241d`) | 2,463,252 | 633,200 | 336,664 | 21,896 | 10,811,620 |
| `vehicles` on | 2,606,824 | 651,248 | 354,520 | 22,056 | 10,811,620 |
| `vehicles` off | 2,464,108 | 633,200 | 336,672 | 21,912 | 10,811,620 |

With the feature off there are no vehicle symbols. A scene with vehicles or a track takes
5,120 bytes of scene arena; each vehicle's state is 120 bytes.

## How to check
```
cmake -S . -B build && cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
node tests/emulator/vehicles.mjs build/Release/p2cook.exe build/editor/Release/mercury-engine.exe build/Release/p2e_race_dump.exe
powershell -NoProfile -ExecutionPolicy Bypass -File tests/emulator/suite.ps1 -OutDir runtime/ps2/build/<new>
```

## Not done
- Hardware validation: pending, not run on a console.
- A playable racing template (M-047).
- The shared records, contracts, README, CHANGELOG and website (not mine).
