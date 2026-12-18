# Play and edit Foundry Circuit

Foundry Circuit is the Arena shooter template. It gives you a small first-person match with
three drones, two weapons, a collision mesh and a navigation grid. In this walkthrough you
learn the match, move a piece of cover, check the route around it and cook the edited map.

You need the Mercury editor. Use a fresh project so you can compare the stock and edited
arena. Desktop Play is sufficient through the navigation check. The last section uses the
cooker from the Mercury tools.

![The stock Foundry Circuit arena in desktop Play](img/arena.png)

## 1. Make a practice copy

1. If a project is open, choose **File > Close project**. The **Projects** window returns.
2. Enter **Foundry Practice** as the name and browse to an empty directory.
3. Select **Arena shooter (sample)** and click **Create**. The Hierarchy should contain
   **Foundry floor**, **Player**, **Drone 1**, **Pump housing** and **Foundry Circuit rules**.
4. Save the project with **Ctrl+S**. The template creates a main map, a second map called
   Cooling Yard, and `scripts/arena.c`. The two maps are linked so cooking can include both.

To make the same practice project from the terminal, run this from a directory where
`p2cook` is available. Use an empty destination directory.

```text
p2cook new foundry-practice "Foundry Practice" arena
```

Open `foundry-practice/project.p2proj` from **Open project file...**. This creates the same
starting content the editor's Arena preset uses.

## 2. Read the match before editing it

1. Press **Play**. The Game view opens with the player on the south side of the room.
   Look for the crosshair, **HP**, **ARC / INF** and the score row near the top.
2. Tap **W** and **S** to move forward and back, and **A** and **D** to strafe. Tap the
   arrow keys to turn and pitch the view. With a pad the left stick moves and the right
   stick looks. Start by facing the centre divider so you can see orientation change.
3. Press **Space** to jump. The view rises and settles back onto the floor. On a pad,
   use Cross. Use the deck stairs for a longer route that changes your height.
4. Point at a drone and press **F**. On a pad, fire with R1. Arc checks the direction
   immediately and its label keeps the `INF` ammunition indicator. A successful hit can
   flash a plus near the crosshair.
5. Press **V** to switch, or L1 or Triangle on a pad. The label changes to **PULSE**
   with a number. Fire with room in front of you and watch the charge travel. A successful
   launch spends one round. The template reuses a bounded pool for those charges.
6. Walk through a glowing pickup after you spend ammunition. The Pulse count should rise
   when you have space for more. Give the pickup time to reappear before retrying the same one.
7. Watch the score row during the fight. **YOU** is your score and **A**, **B** and **C**
   are independent drone scores. When a side gets five, the results panel appears. Press
   **Enter** or Start from the results to restart. Press **Esc** to return to authoring.

### Choose a route around the divider

The middle separator is solid cover. Try crossing the room on both sides of it. On one pass,
use the observation deck and its steps. On the other, stay low and go around the pump.

Keep the crosshair pointed toward an opening as you cross it. The Arc weapon can hit a
drone across an open lane, while the Pulse charge needs time to cross the same space.
Check what happens to the HP display when you stay in sight and when you duck back behind
cover. If your health runs out, the reboot overlay gives you a clear point to compare with a
normal live view.

## 3. Inspect one piece of cover

1. Stop Play, then click **Scene** above the Viewport. The camera is now the authoring view.
   Right-drag to turn it and use the wheel to zoom.
2. In **Hierarchy**, select **Pump housing**. In **Inspector**, find **Transform 3D**,
   **MeshRenderer** and **Collider**. The transform sets where the pump sits. The mesh
   sets how it looks. The collider contributes to the cooked arena collision.
3. In the **Scene** view, tick **Cooked collision and navigation**. The editor draws
   the cooked collision surfaces and the grid the bots can use. The pump should occupy space
   on the floor on the left side of Foundry Circuit's authored layout.
4. Click **Check level**. Read the collision triangle count and the navigation grid size
   against their capacities. Use **Show** next to a result to locate it when the button is
   present. Close the popup before continuing.
5. Tick **Path probe**. Click on two reachable floor points on opposite sides of the cover.
   The first click changes the prompt to **Pick destination**. The second displays a
   waypoint count if the two points connect. Pick a starting point again to replace the path.

The probe uses walkable ground from the cooked scene. Click flat visible floor to place its
points. If the view blocks the floor you want, turn the Scene camera and try from above.
Check the path around the obstacle itself as well as points farther apart on the same side.
A short test can confirm a particular corner, and a longer one checks the route across the room.

## 4. Move the pump and try the route again

1. Turn off **Path probe**, then select **Pump housing** in the Hierarchy.
2. In the Inspector, edit **Position** in the 3D transform. Keep X near `-5.3` and Y
   near `0.65`. Change the Z field from `3.1` to `2.3`. You can Ctrl-click a
   draggable number to type it. Leave the scale as authored so the footprint stays the same.
3. The pump should move a short distance toward lower Z. Its base should stay on the floor.
   Save with **Ctrl+S**, then run **Check level** again. The grid and shape overlay should
   now follow the new position. Check both sides of the pump with **Path probe** again.
4. Press **Play** and walk along the route you used earlier. Try walking directly into the
   pump and around both sides. It should remain solid and offer cover from a different spot.
5. Press **Esc** and use **Ctrl+Z** if you want the previous placement. Save after choosing
   which version to keep.

### Read the outcome of the edit

Compare the route from the starting side to the deck with the route from the starting side
to the far wall. A 0.8 metre move is large enough to change when a player or drone comes into
sight, even though the mesh count can stay the same.

Keep the floor, walls, player spawn and marked patrol points in the scene while you experiment
with cover. Move one object at a time. If **Check level** reports a pinched route after a
larger change, put the object back, reduce the movement or make more room beside it.

## 5. Cook both versions and compare

Run the following from the directory that contains the project folder. If you created your
project elsewhere, use its actual relative path. Run the first command again any time you
want to check the latest saved edits.

```text
p2cook budget foundry-practice/project.p2proj
p2cook cook foundry-practice/project.p2proj foundry-practice/GAME.PAK
```

The budget command prints the project limits and any relevant warnings. The cook command
prints packaged entries and a total, then leaves a `GAME.PAK` file. Look for both maps
among the cooked entries. The package holds the scene data and assets needed by the matching
engine build.

If the cook fails, read its first blocking message and reopen the relevant scene in the editor.
Use **PS2 Budget > Warnings** to locate an affected asset or entity. Check **Navigation grid**
in the scene Inspector if the problem is about paths. Close the scene Inspector popup before
switching back into Play.

## Common mistakes

| What you see | What to check |
|---|---|
| Arrow keys seem to edit the interface | Focus the Game view before using the movement and look controls. |
| A pickup does nothing | Spend a Pulse round before returning to the pickup. |
| The test brings you into a different room | Check the startup scene and whichever scene you are playing in the editor. |
| The pump looks right but movement clips through it | Compare its Collider component and the cooked overlay. |
| A path probe still says **Pick start** | Turn the camera until you can click a walkable floor surface. |
| A drone stays on the wrong side of a new object | Check the cooked grid and try the route with two points on the intended floor. |
| The exported package still looks old | Save the scene before cooking and confirm that the runtime loads the new PAK. |

## Verification

**Verified with** the installed cooker and editor at source commit `6a2a8be`. Generated,
cooked and budget-checked the stock project. Changed the pump's Z position to 2.3 in the
scratch scene file and repeated the cook and budget commands. The host `core.arena`
replay passed with both weapons, a respawn and a route around the separator. The
`level_inspection` test passed. See the work log for editor captures and pending manual
input checks. The stock PS2 match was tested in the PCSX2 emulator only; not yet run on a console.

## Next

Try another low piece of cover, then rerun the same two paths around it. If you want to look
at how bots acquire targets or how the charge pool works, see the
[Foundry Circuit scripting notes](gameplay.html#foundry-circuit). When the route works
offline, [playtest with two local clients](host-game.html).
