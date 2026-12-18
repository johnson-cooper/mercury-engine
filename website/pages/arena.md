# Play and edit Foundry Circuit

Create **Arena shooter (sample)**. This walkthrough starts with the offline match against bots.

## Steps

1. Press **Play**. Move with WASD, look with the arrows, jump with Space and fire with F.
2. Use V to switch weapons. Pulse has limited ammunition. Walk through a glowing charge to replenish it.
3. The first side to five wins. On the results screen press Enter to restart.
4. Stop and inspect the Scene view with **Cooked collision and navigation** enabled. Use **Check level** after changing cover. Check that the floor still connects the spawn areas.

## Common mistakes

Keep **Navigation grid** enabled when cooking an edited arena so drones can route around scenery.

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated, cooked and budget-checked the arena template, and captured the first frames of arena in the installed editor's Play mode. Interactive edits remain to be rerun. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Host a multiplayer game](host-game.html)
