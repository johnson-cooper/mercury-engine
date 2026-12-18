# Explore Relay Station

Relay Station is the first-person 3D sample: a small station with corridors, switches that open doors, and
a collision mesh baked from the level. In this walkthrough you walk it, learn how static and moving
collision differ, move a piece of scenery, add a wall and check collision and navigation.

You need the Mercury editor. The project has one scene, `scenes/main.p2scene`.

## 1. Create the project

1. Choose **File > Close project** if a project is open.
2. Name it **Relay Practice**, choose an empty folder, select **3D first-person (sample game)** and click
   **Create**.
3. Press **Ctrl+S**. Terminal equivalent:

```text
p2cook new relay-practice "Relay Practice" firstperson
```

## 2. Walk the station

1. Press **Play**. The Game view shows the station from the player's eye.
2. **W A S D** walk and strafe. The arrow keys look left, right, up and down. **Space** jumps. **E** uses
   what is in front of you. On a pad the left stick walks, the right stick looks and Cross jumps.
3. Walk to a switch and press **E**. The linked mover (a door) opens a route.
4. Walk into walls and furniture. You should stop; you should not pass through the floor.
5. Press **Esc** to stop.

## 3. See what is solid

1. Click **Scene** above the Viewport. Right-drag turns the 3D camera; the wheel zooms.
2. In the Scene view tick **Cooked collision and navigation**. The cooked collision triangles draw over
   the level.
3. Select a wall in the Hierarchy and read **Collider** in the Inspector. Static scenery is baked into one
   triangle mesh. A moving door instead uses a box, because baked triangles cannot move.
4. Select the door that a switch opens. Compare its Collider with the wall's.

Rule: if it must move at run time, its collision is a box; if it stays still, it can be part of the baked
mesh.

## 4. Check the level

1. Click **Check level** in the Scene view. The result lists the collision triangle count and navigation
   grid size against their capacities, and flags blocked starts, missing floor and disconnected regions.
2. Tick **Path probe**. Click two floor points; with a connected navigation grid the route draws.
3. Close the popup.

## 5. Move a piece of scenery

1. Select a crate or panel in the Hierarchy.
2. Press **W** for move and drag an axis arrow, or type into **Position** in the **Transform 3D**
   component. Ctrl-click a draggable number to type it.
3. Press **Ctrl+S**, run **Check level** and look at the overlay. Play and walk to the spot to confirm it
   is solid.
4. If you prefer a copy, press **Ctrl+D** to duplicate before moving.

## 6. Add a wall

1. Choose **Scene > Add** or use **Add** in the Hierarchy and pick a mesh primitive.
2. Scale it with **R** to a wall shape.
3. Give it a **Collider**. A visible wall without a collider is not solid.
4. Save, run **Check level**, Play and walk into it. Then undo with **Ctrl+Z** if the route is blocked.

If **Check level** reports a pinched route, put the object back or give the corridor more room.

## 7. Cook and read the numbers

```text
p2cook budget relay-practice/project.p2proj
p2cook cook relay-practice/project.p2proj relay-practice/GAME.PAK
```

On the stock project the budget reports 264 KiB of GS textures, 58 KiB of SPU2 samples, 1160 KiB of loaded
data, a 1160 KiB `GAME.PAK`, a 12 KiB arena, and for `scenes/main.p2scene`: 5388 triangles in view, 42 quads,
27 texture switches. It advises that 9 textures can be indexed without changing a pixel, saving about
144 KiB of GS memory. Use [Check your PS2 budgets](check-budgets.html) to act on that.

## Common mistakes

| What you see | What to check |
|---|---|
| The floor can be seen but not stood on | Its Collider component. |
| A door is walked through | It has no box Collider, or its mover moves the visual only. |
| The route probe cannot connect | The floor is not in the navigation grid; check the overlay. |
| Look keys do nothing | Focus the Game view before using input. |
| Moved scenery is not solid in Play | Save, rebuild collision with **Check level**, Play again. |

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated, cooked and
budget-checked the first-person template (figures from this page's run, exit 0) and captured Play's first
frames. Controls are from the template's instructions; door interaction and the custom room steps were not
rerun interactively. PS2 coverage is in [development status](development-status.html), tested in the
PCSX2 emulator only; not yet run on a console.

## Next

[Collision and navigation authoring](collision-navigation.html), [cameras](cameras.html) or
[Foundry Circuit](arena.html).
