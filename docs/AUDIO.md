# PS2 audio

SPU2 backend behind `runtime/ps2/ee/audio.h`. Tested under PCSX2 only;
**hardware validation is pending.**

## Parts

| Part | Role |
|---|---|
| `ee/audio.c` | Loads the IOP modules, uploads samples once, tracks music, sends what the mixer decided |
| `runtime/common/src/mixer.c` | Request queue, voice allocation, levels, loops and music fades, shared with desktop Play ([contracts C16 and C17](INTERFACE_CONTRACTS.md)) |
| `iop/audio.c` (`p2audio.irx`) | SIF RPC server: copies ADPCM to SPU2 memory, sets voices and their pitch, keys them |
| `iop/audio_rpc.h` | RPC protocol shared by both processors |
| PS2SDK `libsd.irx` | SPU2 driver |

Both IRX files are embedded in `game.elf`, so an export stays `game.elf` + `GAME.PAK`.
They are loaded from EE memory with `SifExecModuleBuffer`, after
`sbv_patch_enable_lmb` (the retail ROM loader rejects that call without the patch; the patch
changes IOP RAM only). `rom0:LIBSD` is not used. A PAK without sounds loads nothing.

## Behaviour

- **Upload:** every sound is copied at start-up to SPU2 memory from `0x10000`, on 64-byte
  boundaries, in 16 KiB blocking RPCs. The budget is checked at compile time.
- **Voices** (core 1, 17 of 24): voice 0 is music, voices 1 to 16 are effects.
- **Allocation:** an effect takes the least recently started free voice. With none free it takes
  the lowest priority one, the oldest among equals, unless that one outranks it. Music is never
  taken.
- **Loops:** at most 8 a world, on the same 16 voices. A loop takes a free voice or one of strictly
  lower priority, and waits for one otherwise. A positional loop's levels are worked out again
  each frame. A scene change keys every loop off. The repeat comes from the ADPCM block flags.
- **Pitch:** a loop's rate, 0.5 to 2 times, goes to the voice's pitch register, at key-on and
  whenever it changes.
- **Music:** restarts only when `scene->music` names a different entry. `P2E_NONE` keys it off.
  Looping comes from the ADPCM block flags.
- **Music fades:** out over the old scene's Fade when the next scene has different music, in over
  the new scene's, counted in fixed steps and applied to voice 0's volume registers. Streamed
  music gets its volume before key-on.
- **Per frame:** one non-blocking RPC, only when something changed. If the previous one has
  not completed, commands are kept and sent on a later frame. No allocation.
- **Levels:** each voice has a left and right volume: the request's volume and pan times the
  effects or music bus (and, for music, the fade), scaled from `0x2800` (effects) or `0x1800`
  (music). Master `0x3fff`, full envelope, no reverb. The cooked format has no volume or pan. The
  calls are in [GAMEPLAY.md](GAMEPLAY.md#sound).

Failures at start-up (module load, RPC bind, upload) are returned from `audio_init` and are
fatal, with a message on screen.

## Verified under PCSX2 (2026-12-14, platformer sample)

- SPU2 memory in a save state matched all five sounds of the PAK byte for byte.
- With scripted input and teleports in a test-only copy of `main.c`, the jump, coin, hurt
  and goal triggers each keyed their own voice. A save state taken during repeated effects
  showed voices decoding inside the matching sample ranges.
- A temporary probe in a copy of the IOP module read the SPU2 registers: music envelope
  `0x7fff`, effect envelopes non-zero after key-on and zero once finished, music envelope
  zero after key-off, all voices routed to the output mix.
- Music kept playing across the change from level 1 to level 2.
- 30 effects in quick succession wrapped over the 16 effect voices and left music alone.

## Verified under PCSX2 (2026-12-16, mixer check, R-062)

- A scripted sequence gave the same voice choices on the console as on the host, and the volume
  registers read back from the SPU2 matched. This compares decisions and registers, not sound.
- With loops and music fades (M-041): voice choices, volume and pitch registers, envelopes and
  faded music levels matched the host's. A loop was still sounding after several of its lengths.

## Not verified

- Anything on a real console, including module loading through the retail ROM.
- Audible output: nobody has listened. [`samples/listening`](../samples/listening/README.md) says
  what a person should hear.
- Launch from a loader that leaves another `libsd` resident on the IOP. The game resets the IOP
  for `mass:` and `mc:` boots, but not for `host:` or unknown devices, where loading `libsd.irx`
  could then fail.
- Music keeps playing under the fatal error screen.
