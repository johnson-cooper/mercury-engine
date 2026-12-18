# Build on Lantern Keeper

Lantern Keeper is the scripted top-down 2D sample. You light three lanterns in a night garden, open the
gate, and leave. A well is a save point, fireflies drift across the meadow, and a title menu starts a new
game or continues a save. In this walkthrough you play it, read the scripts that drive it, add a
fourth lantern, and cook the result. Nothing here needs PS2Build; the final cook uses `p2cook`.

You need the Mercury editor. Use a fresh project so you can compare your changes with the stock sample.

## 1. Create the project

1. If a project is open, choose **File > Close project**.
2. In **Projects** enter **Lantern Practice** as the name and choose an empty folder.
3. Select **Scripted 2D game (sample)** and click **Create**.
4. The **Hierarchy** shows the title scene (`scenes/main.p2scene`). Open the Scene menu and open the
   garden scene (`scenes/garden.p2scene`) later.
5. Press **Ctrl+S**. The project contains `scripts/lantern.c`, `assets/` with tiles, sprites and sounds, and
   `prefabs/`.

Terminal equivalent, with an empty destination:

```text
p2cook new lantern-practice "Lantern Practice" gameplay
```

## 2. Play it once

1. Press **Play**. The title scene shows the menu.
2. Press the down and up arrows to move the highlight; press **Enter** on the first item to start a new
   game. The second item resumes a save and flashes a "no save" message if there is none.
3. In the garden, move with the arrows or **WASD**. The player moves on both axes and there is no gravity.
4. Walk onto each lantern. The first time you touch one it lights (its sprite switches to the run clip),
   a sound plays, and the lit counter rises.
5. When all three are lit the gate's bars rise through a keyframe animation.
6. Walk to the well. It sets a checkpoint, saves into slot 0 and flashes a message.
7. Walk through the gate to the exit. The scene fades to the title, and the win counter in variable 1 rises.
8. Press **Esc** to return to authoring.

## 3. Understand the garden

1. Select the player in the Hierarchy and find **Top down (no gravity)**. It is the setting that removes
   gravity. Keep it enabled when you adapt the project.
2. Select the **Ground** tilemap. Tiles marked **Solid** block the player. Pick the Tilemap in the Inspector
   and use the Scene view tools: **V** select, **B** paint, **E** erase, **R** fill a rectangle.
3. Select a lantern. Its **Script** component names behaviour `lantern`, with `param[0]` set to 0, 1 or 2
   (which lantern it is) and `ref` set to the sound played on lighting.
4. Select the gate. Its behaviour `gate` reacts to the event `lit` when the count reaches 3. A keyframe
   **Animation** on the gate moves the bars.
5. Select the meadow entity. Its behaviour `meadow` starts a repeating timer and spawns an entity tagged
   `firefly` from a pool of disabled entities.

## 4. Read the script

Open `scripts/lantern.c`. Its header says: variables 0 lanterns lit, 1 times won, 3 to 5 which lanterns are lit.

| Behaviour | Callbacks | What it does |
|---|---|---|
| `menu` | update, event | Calls `p2e_menu_update` on the `title-item` tag. First item resets variables and loads the garden (`ref`). Second calls `p2e_request_load(w, 0)`. |
| `lantern` | start, contact | Lights on contact, sets its variable, plays its sound, sends event `lit`. On start it relights itself if its variable is set. |
| `gate` | start, event | Plays its keyframes when `lit` reaches 3, or on start if already 3. |
| `exit` | contact, event | Flashes a hint if not all lit, else adds a win and loads the title scene. |
| `well` | contact, event | `p2e_checkpoint`, `p2e_request_save(w, 0)`, then a message on `P2E_EVENT_SAVED`. |
| `meadow` | start, event | A 0.4 second repeating timer spawns a firefly from the pool. |
| `firefly` | start, update, event | Drifts, then despawns itself after 2.8 seconds. |

The behaviours are listed once, at the bottom of the file, in `P2E_REGISTER`.

## 5. Add a fourth lantern

1. In the garden Hierarchy select a lantern and press **Ctrl+D** to duplicate it.
2. Move the copy with the **W** tool to open ground. Make sure it does not sit on a Solid tile.
3. In the Inspector, set the script **param 0** to `3`. Lantern variables are 3 + param, so this uses
   variable 6.
4. In `scripts/lantern.c` change `#define LANTERNS 3` to `4`.
5. Because the gate reads `lit(w) >= LANTERNS`, the gate now opens only after all four.
6. Save with **Ctrl+S**. Play, light all four and watch the gate open.

If the fourth lantern does nothing, check that its Script behaviour is `lantern` and that it has a
**Trigger** of kind **Script only**.

## 6. Cook and check

```text
p2cook budget lantern-practice/project.p2proj
p2cook cook lantern-practice/project.p2proj lantern-practice/GAME.PAK
```

On the stock project the budget prints 80 KiB of GS textures with 8 KiB of palettes, 108 KiB of SPU2
samples, 150 KiB of loaded data, a 150 KiB `GAME.PAK` and a 6 KiB arena. The first frames are
`scenes/main.p2scene` (51 quads, 1 texture switch) and `scenes/garden.p2scene` (316 quads, 5 texture
switches, 2.0 screens of 2D). Both commands exit 0.

## Common mistakes

| What you see | What to check |
|---|---|
| Play shows the title after you edit the garden | The startup scene is the title. Use the menu to enter the garden, or make the garden the startup scene from the **Scene** menu while testing. |
| Player falls or slides | **Top down (no gravity)** is off on the player. |
| A new lantern never lights | Its `param[0]` repeats another lantern's, or it has no trigger. |
| The gate never opens | `LANTERNS` and the number of lanterns disagree. |
| Fireflies stop appearing | The pool is all in flight. They return after 2.8 seconds; `p2e_spawn` returns `P2E_NONE` when empty. |
| Edited script ignored | The editor recompiles scripts when Play starts; read **Console** for compiler errors. |

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated, cooked
and budget-checked the gameplay template (figures in section 6 were produced for this page with the built
`p2cook`, exit 0), and captured the first frames of Play. The script table is from
`samples/gameplay/scripts/lantern.c`. The fourth-lantern edit and the in-editor key presses were not rerun
interactively for this page. PS2 runtime coverage is tracked in [development status](development-status.html).
Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Build a menu and HUD](menu-hud.html), [test save and load](save-load.html) or
[add sound](sound-music.html).
