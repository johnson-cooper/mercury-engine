# Your first 3D level

A room you can walk around, with a door that opens. 3D units are metres and **y is up**.

![The first-person sample being edited](img/dungeon.png)

The **3D first-person (sample game)** template shows the finished ideas; press Play in it first.
Then make a new project with **Empty 3D scene**.

## 1. Set the mood

Click an empty part of the Hierarchy so that nothing is selected: the Inspector shows the scene.
Under **3D light and fog** set **Ambient**, the **Sun** colour and where it comes **from**, and
optionally fog. Fog with a near end hides the far plane and costs nothing.

## 2. A floor and walls

**Add > Cube**, name it `Floor`, and set **Scale** to 10, 0.2, 10 and **Position** y to -0.1.
With it selected press **Add component > Collider** and leave it on the mesh triangles.

In **MeshRenderer** set **Lighting** to *Baked (static)* for scenery: light is computed once,
when the game is built. Make walls the same way (**Ctrl+D** duplicates) and place them with
**W** (move), **E** (rotate) and **R** (scale).

## 3. A player

**Add > Empty**, name it `Player`, set its Position y to 0, and **Add component > FpsPlayer**.
Then **Add > Camera** if the scene has none. Press Play: WASD walks, the arrow keys look, Space
jumps, E uses.

## 4. A door

1. Add a cube that fills a gap in a wall, name it `Door`, and give it a **Collider** with the box
   option, since it moves.
2. **Add component > Mover**: set **Travel (m)** to 0, 3, 0 and tick **Waits for a switch**.
3. Add an **Empty** just in front, **Add component > Trigger**, choose the **Switch** kind, pick
   the door as its target, and tick **Needs the use button**.

Press Play, walk up and press E.

![The first-person sample running in Play mode](img/dungeon-play.png)

## 5. Keep it fast

The console is modest. A few hundred triangles for a prop and a few thousand for a large piece
of a level is a good budget. Set **Hide past (m)** on small objects, and use **Detail by
distance** to swap in simpler meshes. Watch the **PS2 Budget** window.

## Models from Blender

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated and cooked the first-person sample and
captured its first Play frames in the installed editor. The steps for assembling a new room
remain to be rerun. The PS2 build was tested in the PCSX2 emulator only; not yet run on a console.

Export glTF (`.glb`) or OBJ, apply scale and rotation first (Ctrl+A in Blender), and drag the
file into the editor. Details: [Tutorials](tutorials.html#models-from-blender).
