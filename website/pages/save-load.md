# Test save and load in Lantern Keeper

Use a fresh **Scripted 2D game (sample)** project and a disposable save slot.

## Steps

1. Play from the title and start a game. Light a lantern before saving so you have progress to compare.
2. Use the garden's save point. Return to the title by stopping and starting Play.
3. Select the title menu's continue action. Check the lantern state after the garden opens.
4. When adapting the script, store durable state in game variables. Restore visuals from those values when the scene starts.

## Common mistakes

Objects that were simply disabled before saving can come back if startup code does not reconstruct their state from the save.

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated and cooked the gameplay template including its save-point sound and scripts; interactive save/load remains to be rerun. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Save API and limits](gameplay.html#saving)
