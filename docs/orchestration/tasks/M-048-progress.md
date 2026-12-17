# M-048 progress: PS2 network client

Branch `johnson-cooper/mercury-ps2net`, base `495b55b`.

## Design (in progress)

- `network` feature bit 10, off by default also in new projects, needs 3D. No PAK or ELF marker bit.
- Portable, host-tested: `runtime/net/src/netconfig.c` (NETWORK.CFG), `netplay.c` (client states).
- PS2 only, compiled only with the feature: `runtime/ps2/net/` (modules, lwIP, UDP, status screens).
- The network build lowers the main thread to priority 96: lwIP and NetMan threads run at 86 to 89
  and the game loop never sleeps.

## Done

- Read the protocol, client, probe, feature staging and PS2SDK netman and lwIP sources.
- Baseline ELFs from `495b55b` before any change: staged `build/m048-base/build/bin/game.elf`
  2,607,960 bytes, unstaged `runtime/ps2/build/m048-base/bin/game.elf` 2,606,936 bytes.
- Private PCSX2 instance set up for this worktree (slot 20).

## Next

Portable code and CTest, then feature selection and export, then the PS2 layer and the PCSX2 check.

## How to check

`node tools/emulator/pcsx2-instance.mjs status`
