# M-041 report: looping effects, sound handles and music transitions

Branch `johnson-cooper/mercury-loops`, from `5286a22`. **Finished.** Nobody has listened to any of
it, and nothing has run on a console.

## Done

- C17 in shared code (`mixer.c`): 8 loops a world, handles, positional loops that follow source and
  listener, pitch, voice rules, waiting loops, loops stopped by a scene change, music fades counted
  in fixed steps. PS2 and desktop backends; the IOP sets pitch and reports pitch and envelope.
- `Loops` on a sound asset: Inspector, `.meta`, editor Play and `p2cook`. Over 256 KiB fails the
  cook. A Player or Trigger sound field with a looping sound warns. A `Loops` sound's first ADPCM
  block uses filter 0, so it decodes the same on every repeat; other sounds cook as before.
- Host tests for the handle, voice, position, fade and setting rules.
- `samples/listening`: parts 12 to 16 (looping hum, moving hum, pitch, two music fades), a second
  scene, and what a person should hear.
- Docs: `GAMEPLAY`, `AUDIO`, `TUTORIALS`, `ASSET_PIPELINE`, `TESTING`, `MEMORY_BUDGETS`,
  `BENCHMARKS`.

Commits: `ca57b08`, `6ecc674`, `6df181f`, `1b02ae3`, `e0446e1`, and this report.

## Results (2026-12-16)

| What | Result |
|---|---|
| MSVC Release build | No warnings |
| CTest Release | 32 of 32 |
| CTest, `-DP2E_ASAN=ON` | 32 of 32. That tree prints C5072 and LNK4302 because it has no debug data |
| 70 s of editor Play of `samples/listening`, ASan build | No AddressSanitizer report |
| Inspector | `Loops` shown for the selected sound; unticking removed `loops` from its `.meta` |
| PCSX2 `mixer` | 125 voice, 60 volume register, 18 envelope and pitch, 181 of 181 fade lines match the host; 2 faded music levels read back. Audio step 6 us average, 36 us worst |
| PCSX2 `streaming`, `walkthrough`, `gameplay`, `features`, `arena`, `rpg`, `combat`, `enemy`, `dialogue` | Pass, no `warning:` |
| Default ELF | 2,232,548 to 2,262,060; stripped 598,256 to 602,608 |
| `audio` off | Links (`features`); stripped 569,892 (M-038: 568,996) |

`P2eWorld`, `P2eGame`, `P2eMixer` and `P2eMix` changed. The `dialogue`, `enemy`, `combat`, `arena`
and `rpg` checks built their script fixtures with the PS2 toolchain. PCSX2 figures are emulator
figures.

**Desktop signal.** The listening sample was recorded at real speed through SDL's disk audio
driver and its spectrum compared with the script: centre, left and right beeps, the loop moving
across, the pitch rising and both fades appear in order. This is not listening. A recording made
with `--screenshot` is useless for this: that mode runs one game tick a frame, far faster than the
sound.

## For the coordinator

Behaviour worth knowing:

- A scene's music now fades in at start-up and between scenes with different music whenever
  **Fade (s)** is above 0. Existing projects will sound different there.
- Loops keep sounding during a scene's fade out and stop when the screen switches.

Where C17 is silent, what was done:

- `p2e_loop_set_level` is ignored on a positional loop, `p2e_loop_set_position` on the other kind.
- A range of 0 or less returns handle 0.
- A sound used as music and as a loop is packed once.
- In one step, queued one-shots take voices before waiting loops do.
- The handle counter is not saved. A handle kept in a saved variable could match a new loop after
  a load in a new session; `GAMEPLAY.md` says not to keep one.

Records outside this task's files: contract C17 still says "planned" and has no "As built" note;
`DEVELOPMENT_STATUS.md`, the README, the changelog and the website do not mention loops or fades.

## Not done

- Listening, on desktop or PCSX2. The sound is **not verified**.
- Hardware.
- The rest of the emulator suite.

## How to check

```text
"C:/Program Files/CMake/bin/cmake.exe" --build build/msvc --config Release
"C:/Program Files/CMake/bin/ctest.exe" --test-dir build/msvc -C Release
node tests/emulator/mixer.mjs build/msvc/Release/p2cook.exe
node tests/emulator/<name>.mjs build/msvc/Release/p2cook.exe
```

Uncommitted: nothing.
