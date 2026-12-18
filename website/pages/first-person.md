# Explore Relay Station

Create a project with **3D first-person (sample game)**.

## Steps

1. Press **Play**. WASD walks, the arrows look, Space jumps and E uses.
2. Walk up to a switch and press E. The linked mover opens a route.
3. Stop, select a wall and inspect its **Collider**. Compare the wall with a moving door: baked static collision uses mesh triangles, while a moving door uses a box.
4. Make a copy of a piece of scenery and use **W** to move it out of the route. Play again and check the walkway.

## Common mistakes

If the rendered floor cannot be stood on, inspect its Collider component.

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated, cooked and budget-checked the firstperson template, and captured the first frames of firstperson in the installed editor's Play mode. Interactive edits remain to be rerun. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Make a 3D room](first-3d-level.html)
