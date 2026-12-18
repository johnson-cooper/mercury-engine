# Collision and navigation authoring

Collision decides what blocks the player and shots. Navigation lets scripted entities find a route. Both are baked by the
cooker and can be checked in the editor before you run the game.

## Collision

1. Select a floor, wall or prop and add a **Collider**.
2. Static colliders are baked into a triangle mesh. A thing that must move at run time (a door, a lift) uses a box
   collider.
3. Trigger volumes use a **Trigger** component. Kinds include **Script only**; other kinds call your script's `contact` too.
4. Tick **Cooked collision and navigation** in the Scene view to see what the cooker kept.
5. Click **Check level**. It reports collision triangle and navigation grid counts against capacity, blocked starts,
   missing floor and disconnected regions. **Show** selects the cause when present.

## Navigation grid

1. Click empty space in the Hierarchy and tick **Navigation grid**.
2. The cooker samples static collision in 0.5-unit cells, doubled until the level fits 128 by 128, and floods from the
   player start using the player's radius, height, step height and the slope limit.
3. What the player cannot walk from the start is not in the grid. There are no jumps or drops.
4. One floor per place. Under a bridge only the floor the flood reaches first has paths, and the cook warns.
5. Moving boxes (doors, lifts) are not in the grid. The level may be 512 units across and within 327 units of height zero.
6. Use **Path probe**: click two floor points; connected points draw a route and a waypoint count.

## Costs

| What | Cost |
|---|---|
| Grid | 3 bytes a cell in the pack, 5 bytes a cell of the arena, plus 34 KiB: about 42 KiB for 20 by 20, 114 KiB largest |
| Search step (PCSX2) | slowest measured step 0.66 ms; no-route across the largest grid took 222 steps (3.7 s) |

The timings are emulator figures, not console ones.

## Queries from a script

`p2e_query_ray`, `p2e_query_segment` and `p2e_query_sphere` test the selected collision geometry (see the reference). For sight use
`p2e_query_segment` from the looker's eye to the target. `p2e_hitscan` tests triangles, moving boxes and live trigger boxes.

## Verification

The Arena walkthrough ran `level_inspection` and checked the cooked overlay; the rest comes from the gameplay guide's
navigation section. See [Play and edit Foundry Circuit](arena.html) for a worked edit.

## Next

[AI and enemies](ai-enemies.html).
