# Make a complete small game, from empty project to console ISO

This tutorial walks the whole path with a small 2D game, "Coin Dash": collect coins, avoid a hazard and reach a flag.
It uses what the editor already provides: components for players, collectibles, hazards and exits, a short C script for the score, scene music,
a budget check and an ISO export. Where a step needs a console or PS2Build, it says so. Steps 1 to 8 need only the editor.

## 1. Start the project

1. Open the editor and choose **Platformer (sample)**. (The **Empty 3D scene** template is also available, but the command-line
   `p2cook new ... empty` is not; empty projects are created from the editor.)
2. Name it **Coin Dash**, choose an empty folder and click **Create**. Press **Ctrl+S**.
3. Press **Play** to play the stock level so you know what the pieces do. **Esc** stops.

CLI equivalent: `p2cook new coin-dash "Coin Dash" platformer`. Stock budget: 144 KiB GS textures, 112 KiB SPU2, `GAME.PAK` 252 KiB.

## 2. Build a level

1. Open `scenes/level2.p2scene` from the **Scene** menu, or create a new scene.
2. Select the **Tilemap**. In the Scene view press **B** to paint, **E** erase, **R** fill a rectangle. Mark floor tiles **Solid**.
3. Add platforms, a few coin entities (collectible components), a hazard and the flag (exit component). Use **Ctrl+D** to duplicate.
4. Make the scene the startup scene from the **Scene** menu while testing.
5. Save and Play after each addition.

## 3. Show the score

1. Add a **Text** entity with **Fixed on screen (HUD)** and the text `Coins {c} / {t}`. `{c}` shows collected, `{t}` the total.
2. Play and collect a coin; the number changes.

## 4. Add a script

1. Add `scripts/dash.c`:

```c
#include "p2e/game.h"

static void checkpoint_contact(P2eWorld *w, P2eScript *self, int entered)
{
    (void)self;
    if (entered) p2e_checkpoint(w);
}

P2E_REGISTER({.name = "checkpoint", .contact = checkpoint_contact});
```

2. Add an entity with a **Trigger** of kind **Script only** and a **Script** behaviour `checkpoint`.
3. Play. Walk through the trigger, fall into the hazard, and you respawn there. Compiler errors appear in **Console**.

(The stock platformer already has no script, so adding a first one is a project change; if the project has none, the editor compiles scripts only when
a `scripts/` folder exists.)

## 5. Add sound and music

Follow [Add a sound effect and scene music](sound-music.html): pick a coin sound and the scene theme.

## 6. Check budgets

```text
p2cook budget coin-dash/project.p2proj
```

Fix every error (exit 1), then apply texture advice, such as `tiles.tga ... can be indexed ... saving 56 KiB`. See [Check your PS2 budgets](check-budgets.html).

## 7. Cook

```text
p2cook cook coin-dash/project.p2proj coin-dash/GAME.PAK
```

It prints each entry and the total.

## 8. Test the game flow

Play from the title through the flag. Check that the exit loads what you expect and that a save works if you added one ([Test save and load](save-load.html)).

## 9. Build for the PS2

1. **Help > Set up tools...** installs or finds PS2Build and PCSX2.
2. **F5** builds and starts PCSX2.
3. If it fails, read the **Console**.

## 10. Export

1. **Build > Export ISO image...** and pick `coin-dash.iso`. CLI form: `p2cook export <project.p2proj> coin-dash.iso --elf <game.elf>`.
2. Boot the ISO in PCSX2. Keep `LICENSES.TXT` with anything you share.
3. A console run is not verified by this project. See [Play it on a PS2](play-on-console.html) and [Packaging](packaging-distribution.html).

## What was and was not tested

The platformer template, its budget and cook were run; the platformer ELF and ISO boot in PCSX2 was recorded earlier. The Coin Dash edits above were not built end to end for this page, and
no console was used.

## Next

[Build on Lantern Keeper](top-down.html) or [Native C scripting reference](scripting-reference.html).
