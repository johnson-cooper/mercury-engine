# Your first 2D game

You will take the platformer template, change it, and run it on a PlayStation 2 (emulated).
About twenty minutes. You need the editor installed ([Get started](getting-started.html));
PS2Build and PCSX2 only for the last two steps.

## 1. Create the project

In the welcome window, type a **Name**, **Browse...** to an empty folder, choose **2D platformer
(sample game)** and press **Create**.

![A new platformer project](img/platformer.png)

## 2. Play it first

Press **Play**. Move with the arrow keys or WASD and jump with Space; a gamepad works too.
Collect coins, avoid the spikes and the blobs, reach the flag. **Esc** stops, and everything
goes back to how you left it: Play never changes your scene.

## 3. Change how it feels

Click **Player** in the Hierarchy. In the Inspector find the **Player** component and raise
**Jump speed** from its current value by about a quarter. Press Play: you jump higher. **Ctrl+Z**
undoes the change if you liked it better before.

## 4. Paint the level

Click **Level** in the Hierarchy: it is a **Tilemap**. Press **B** to paint, scroll the Inspector
to **Tiles**, click a tile, then drag in the Viewport. **E** erases, **R** fills a rectangle,
**V** goes back to selecting.

Under the tile palette, a tile can be **Solid** (ground), **One-way** (jump up through it) or a
**Hazard** (spikes). The flags belong to the tile, so every copy of it behaves the same. Tick
**Collision** above the Viewport to see them.

## 5. Add something

Press **Add** above the Hierarchy and choose **Collectible**. Drag it in the Viewport to where
you want it. Give it a picture in **SpriteRenderer > Texture**, or select an existing coin and
press **Ctrl+D** to duplicate it, which is quicker.

The same menu has **Hazard** and **Level exit**. An exit's **Needs every collectible** makes the
player collect them all first; **Opens** chooses the next scene.

## 6. Use your own art

Drag a PNG onto the editor window. It appears under **Assets** and can be chosen as any sprite's
texture. Keep it small: all textures of one scene share about 1.27 MiB of graphics memory. The
**PS2 Budget** window tells you when a texture can be stored in less without changing a pixel;
press **Use auto format**.

## 7. Save

**Ctrl+S**, or **Save** on the toolbar.

## 8. Run it on PS2

Set up [PS2Build and PCSX2](getting-started.html#2-set-up-ps2build) once, then press **Build and
Run** (F5). The first build takes a while. The game starts in PCSX2, and its frame times appear
under **PS2 Budget > Profiler**.

## 9. Share it

**Build > Export game folder...** or **Export ISO image...**. See
[Play it on a PS2](play-on-console.html).

## Next

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated and cooked the platformer, checked its budgets,
and captured its first Play frames in the installed editor. The interactive edits and export
remain to be rerun. The PS2 build was tested in the PCSX2 emulator only; not yet run on a console.

A moving platform is a sprite with a **Mover** component. Animate the hero with
**SpriteAnimation**. Then [write your first script](first-script.html).
