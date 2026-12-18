# Build on Lantern Keeper

Use the **Scripted 2D game (sample)** template. It includes a title scene, a top-down garden and C behaviours.

## Steps

1. Create the template and press **Play**. The title menu opens.
2. Start a new game and move with the arrows or WASD. The player moves on both axes without gravity.
3. Stop and open the garden scene. Select its player and look for **Top down (no gravity)**. Keep this enabled when adapting the project.
4. Paint another patch of ground. Keep blocking walls on tiles marked **Solid** and test that you can walk around the patch without crossing the walls.

## Common mistakes

If Play shows the title after you edit the garden, check the project's startup scene and use the title menu to enter the garden.

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated, cooked and budget-checked the gameplay template, and captured the first frames of gameplay in the installed editor's Play mode. Interactive edits remain to be rerun. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Menus and HUD](menu-hud.html)
