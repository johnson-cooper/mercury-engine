# M-038 report: audio mixing and voice priority

Branch `johnson-cooper/mercury-audio`, from `d158d9e`. **Done, except that nobody has listened to
it** and nothing has run on a console. Nothing is uncommitted.

## What was built

- `runtime/common/src/mixer.c`, `include/p2e/mixer.h`: the script calls, the request queue, voice
  allocation and levels, in integers once a request is queued. Both platforms use it.
- Calls: `p2e_play_sound` (unchanged), `p2e_play_sound_ex`, `p2e_play_sound_at`,
  `p2e_set_effects_volume`, `p2e_set_music_volume`.
- PS2: the play command carries volumes, set before key-on; a volume change restarts nothing; the
  status reply has all 17 voices' volume registers read back from the SPU2.
- Desktop Play: same allocator and levels, stereo, 17 voices (was 8 effects and music).
- `tests/fixtures/mixer/`, `core.audio`, `tests/emulator/mixer.mjs` (in `suite.ps1`),
  `samples/listening/`.

## For the integrator

**Public structs changed.** `P2eWorld.sounds` is now `P2eSoundRequest[]`, and the world has
`sound_steps`, `bus_volume` and `bus_set`. Script libraries need a rebuilt editor (the ABI check
says so). `tests/emulator/streaming.c` wrote `sounds[]` directly and now calls `p2e_play_sound`.

**Choices C16 does not settle** (all documented in `docs/GAMEPLAY.md`; please check them):

- 3D pan is the camera-right part of the *direction* to the source, easing to centre within one
  unit. 2D pan is the horizontal offset over 320 pixels. A scene is "3D" when it has a camera that
  can be looked through (or an editor view override).
- A source at exactly the range is silent, so it is not queued.
- Steps are counted in the world (`sound_steps`), so neither the editor's step loop
  (`editor/viewport`, not mine) nor `main.c` had to change.

**Outside C16, fixed on the way:** desktop Play decoded streamed (long) music from the wrong
offset, reading past the sound's header into other data. It now reads it where the PAK has it.

**Records I do not own that are now stale:**

- `docs/AUDIO.md`: "Stealing: ... round-robin" and "Levels: fixed ... no volume or pan". Replace
  with a pointer to `docs/GAMEPLAY.md#sound`.
- `docs/TUTORIALS.md` near line 196: "a new one replaces the oldest. There is no volume or pan".
- `docs/INTERFACE_CONTRACTS.md` line 47: a platform now passes the world to `p2e_mixer_update`
  instead of reading `sounds[0..sound_count)`; C16 is still marked "planned".

## Results (2026-12-16, this machine)

| Check | Result |
|---|---|
| MSVC Release (`build/msvc`) | built, no warnings |
| `ctest` Release | 32 of 32 |
| `ctest` with `-DP2E_ASAN=ON`, RelWithDebInfo | 32 of 32, no report |
| ASan editor, Play, listening project, 45 s | no report |
| `mixer.mjs` | 71 voice lines and 20 register lines match the host; no warnings |
| `walkthrough`, `gameplay`, `streaming`, `features`, `arena`, `rpg` | exit 0, no `warning:`/`error:` |
| `dialogue`, `enemy`, `combat`, `disc`, `mmce`, `recovery`, `soak.mjs 8 18` | exit 0, no `warning:`/`error:` |

The combined `suite.ps1` was **not** run as a whole. `streaming` first failed on the struct change
(above) and passed after the fix.

Default ELF: 2,201,864 to 2,233,184 bytes (stripped 595,952 to 598,256; BSS +576). The `audio`-off
build links: 2,153,068 to 2,179,604 (stripped +384). Tables in `docs/MEMORY_BUDGETS.md`, cost in
`docs/BENCHMARKS.md` (worst audio step 24 us in PCSX2; emulator figures).

## Not done

- **The sound has not been heard.** `samples/listening/README.md` lists what a person should hear,
  in desktop Play and PCSX2. What was measured instead: desktop Play's output, captured with SDL's
  disk audio driver, had the expected left/right and relative levels for each part (before the
  crowd's hum was halved); in PCSX2 the project built, ran 2,400 frames without errors or dropped
  updates, and its audio output was not captured.
- PCSX2's check compares voice choices and volume registers, not output samples.
- Hardware: pending.

## How to check

```text
cmake -S . -B build/msvc -A x64 && cmake --build build/msvc --config Release
ctest --test-dir build/msvc -C Release
node tools/emulator/pcsx2-instance.mjs setup
node tests/emulator/mixer.mjs build/msvc/Release/p2cook.exe
```

`cmake` must be the Windows one: Git Bash on this machine finds devkitPro's MSYS `cmake` first.
The check logs of this run are in `build/checks/` (ignored by git).
