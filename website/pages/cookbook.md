# Gameplay cookbook

Open a template project first. Select a recipe in step 1, then use step 2 to verify it.

## 1. Try a change

| Goal | Edit and expected result |
|---|---|
| Make a jump-through platform | Set a palette tile to One-way, paint it, then check that the player can jump from below and land from above. |
| Put a hazard on spikes | Mark the spike tile Hazard and check that touching it respawns the player. |
| Make a checkpoint | Use the platformer checkpoint logic before a difficult section, then take damage and check where the player returns. |
| Require every coin | On the exit, turn on Needs every collectible. Try the exit both before and after collecting the last item. |
| Add a second room | Create a scene and set it as the target of a level exit. Walk through and check the new scene opens. |
| Make an overhead player | Enable Top down (no gravity) and test both movement axes against solid tiles. |
| Follow the 2D player | Add CameraFollow to the player and confirm the level scrolls as the player moves. |
| Keep score visible | Add Text, use a variable token such as `{v0}` and turn on Fixed on screen (HUD). Scroll the camera to test it. |
| Show the coin total | Use the text tokens `{c}` and `{t}` for collected and total. Pick up a coin and check that only the collected count changes. |
| Build a focus menu | Duplicate a selectable title entry from Lantern Keeper and adapt its behaviour and tag. Use the D-pad and Cross to test it. |
| Make a door | Give it a box collider and a Mover, then link a Switch trigger. Test with the use button. |
| Bake scenery lighting | Set a static mesh to Baked (static), then cook and check the lit surface in Play. |
| Find separated floor | Enable Cooked collision and navigation and use Check level. Fix the walkable gap before tuning bot movement. |
| Test a bot route | Use Path probe to select two floor points around a barrier. Check the route against the cooked grid. |
| Give distant objects simpler shapes | Set Detail by distance and compare the object near and far, then inspect triangle counts. |
| Choose a lossless texture format | Use the PS2 Budget warning's auto format action for an eligible texture and check that the picture still matches. |
| Reuse an effect entity | Make a disabled pool with one tag and activate members with the spawn API. Handle an exhausted pool without adding entities. |
| Play one sound per press | Use newly pressed buttons for a short effect and hold the button to check that it fires once. |
| Keep music out of resident effects | Use the scene music picker for long tracks. Check resident SPU2 sample use in PS2 Budget. |
| Save between active play sections | Request a save on a menu or at a checkpoint, then look for the save result before showing confirmation. |
| Check both sides of a network game | Start two clients, switch keyboard focus between them and compare what each sees when the other moves. |
| Check the distant camera view | Open the most demanding view in PCSX2 and compare late-frame counts before and after hiding distant details. |

## 2. Compare in Play

Save before playing. Try the normal interaction and its failure case, such as a full pool or
a blocked exit. Stop Play, undo if needed and save again.

## Common mistakes

Make one change at a time so you can tie a change in game behaviour to the edit that caused it.

## Next

[Full project walkthroughs](first-2d-game.html) and [native C scripting](scripting-reference.html).
