# Scene view controls

Open a 2D or 3D project. Select an entity in the Hierarchy to edit it in the Scene view.

## 1. Navigate

Choose **Scene** above the Viewport to edit. Use right-drag to turn the 3D view or pan the
2D view, and the wheel to zoom. In the flat view, **Frame** fits the canvas. Choose **Game**
to see the game camera.

## 2. Change the scene

In 3D, W chooses move, E rotates and R scales. Drag an axis on the selected entity's gizmo.
In 2D, V selects, B paints a selected tile, E erases and R fills a rectangle. Select a Tilemap
and pick a tile in the Inspector before painting. When sprites or meshes overlap, click repeatedly
in the same spot to cycle through every item underneath; once an underlying item is selected, drag
it directly without the overlapping item stealing focus, or use the toolbar **Lock** toggle and
**Pick... / Sel** dropdown to choose and lock selection. Ctrl+Click toggles entities in a
multi-selection, Shift+Click adds them, and dragging on empty space draws a marquee box; with
multiple entities selected, the 3D gizmo transforms them together around their group centroid and
2D drag moves all selected entities together while preserving spacing. Toggle **Snap** (or hold
**Ctrl** while dragging) to align evenly to the **Grid...** step. Ctrl+Z undoes the edit in a
single step.

## 3. Verify collision and navigation

1. Turn on **Cooked collision and navigation** in the Scene view. See the collision and the
   cooked navigation that will be used by the game.
2. Click **Check level**. Look for blocked starts, missing floor and disconnected regions.
3. Use **Path probe** and pick two floor points. When the navigation grid connects them, the
   overlay shows the route.

## Common mistakes

An entity can be visible without a collider. A visible floor can also lack navigation coverage.
Compare the overlay against the geometry before blaming a controller or enemy behaviour.

## Next

[Build a small 3D room](first-3d-level.html) or [paint a platformer](first-2d-game.html).
