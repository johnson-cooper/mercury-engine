# M-047 racing slice: report

Worker: Claude, branch `johnson-cooper/mercury-racing`, base `a04cd55`, 2026-12-17.

## Commits
- `0cd44c9` template, race script, desktop replay test
- `3fbeb48` console check, added to `suite.ps1`
- `5faef56` tutorial, gameplay, testing, memory and frame figures
- this report

## What there is
- Template "Racing" (*Sunspur Circuit*): `tools/asset_cooker/racing.cpp` generates the circuit,
  cars, art and sounds; `samples/racing/scripts/racing.c` runs menu, countdown, race, results.
- Editor New Project entry, `p2cook new <dir> <name> racing`, and
  `p2cook racetrack <project.p2proj>` to rebuild after editing `data/track.txt`.
- No runtime, loader, format or contract change, and no new engine call.
- Two rules live in the script: a car that hits a wall hard stalls for 45 steps (without it,
  riding the walls cost nothing and careless driving was as fast as tidy); skid marks and dust.

## Opponents' skill
The computer driver corners at 0.8 of the turn limit, so the rivals' cars steer 145 deg/s against
the player's 125, with skills 1.0, 0.95, 0.9. Checked with three pad bots, race time in seconds
(`p2e_racing_tests <dir> tests/unit/racing/expected.txt --calibrate 145 1 0.95 0.9`):

| Pad bot | Player | Rivals | Place |
|---|---:|---|---:|
| Tidy (stick, late braking) | 67.80 | 69.62, 72.77, 76.32 | 1 |
| Ordinary (D-pad, more in hand) | 68.40 | 69.63, 72.77, 76.32 | 1 |
| Careless (accelerator held, steers late) | 76.12 | 69.65, 72.77, 76.37 | 3 |

At 135 deg/s the careless bot was still 3rd; at 160 the ordinary bot lost. These are bots: no
person has played it on a pad, so the difficulty is untested with people.

## Results
| Check | Result |
|---|---|
| `p2cook new ... racing`, `cook`, `budget` | No blockers or warnings |
| Editor Scene, budget and Play pictures | Looked at |
| MSVC Release, full build | No warnings in the incremental build of the changed files |
| `ctest --test-dir build -C Release` | 40/40 |
| `-DP2E_ASAN=ON -DP2E_BUILD_EDITOR=OFF`, CTest | 37/37; build warnings only C5072 (no debug information) and linker LNK4302 |
| `node tests/emulator/racing.mjs build/Release/p2cook.exe` | Passed |

Console check (PCSX2, emulator figures): order `0123`, three laps each, as on the desktop; every
lap and finish within 1 step; 0 late frames of 4,873, EE work 2,480 us average and 6,267 us worst;
best lap (1325 steps) read back from the card after a restart. Pictures of the countdown, race,
results and restored menu were looked at. Memory: `docs/MEMORY_BUDGETS.md`.

The two card accesses are late frames, counted apart: the save at the results 480 ms, the load at
start 69 ms. The template saves only at the results or when leaving a race.

## Not done
- Full emulator suite: not run (no runtime, loader or format change). The new `racing` step was
  run by itself, not through `suite.ps1`.
- Editor build of the ASan configuration.
- Hardware validation: pending. Nothing was run on a console.
- How it sounds: not listened to by a person.
- Network race: a later task.
- README, CHANGELOG, website and shared records: not edited (not owned).

## Check
`cmake --build build --config Release`, `ctest --test-dir build -C Release`, then with the private
instance stopped `node tests/emulator/racing.mjs build/Release/p2cook.exe` (pictures and logs in
`build/racing-emu-*`; the run behind the figures above is `build/racing-emu-TxtUYD`).
