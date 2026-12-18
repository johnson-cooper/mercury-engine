# Tutorials

Start with [GETTING_STARTED.md](GETTING_STARTED.md). Each tutorial here is independent.

- [A 2D platformer](#a-2d-platformer)
- [A top-down RPG](#a-top-down-rpg)
- [Starting from the RPG template](#starting-from-the-rpg-template)
- [A 3D scene](#a-3d-scene)
- [Models from Blender](#models-from-blender)
- [PS2-friendly textures](#ps2-friendly-textures)
- [Music and sound effects](#music-and-sound-effects)
- [Gameplay logic](#gameplay-logic)
- [Menus](#menus)
- [Saving memory](#saving-memory)
- [Hardware limits](#hardware-limits)
- [Deploying to a console](#deploying-to-a-console)

The screen is 640x448. 2D positions are pixels, x to the right and y down. 3D units are metres,
y up.

## A 2D platformer

The **2D platformer** template is the finished version of this.

1. Create an **Empty 3D scene** project, then **Scene > New 2D scene** and **Make this the
   startup scene**.
2. Import a tileset: one image holding a grid of equal tiles, for example 128x128 with sixteen
   32x32 tiles.
3. **Add > Tilemap**. In the Inspector choose the tileset, set **Tile size** to your tile's
   pixels, **Tileset grid** to its columns and rows (4, 4 above) and **Map size** (press Enter).
4. Click a tile in the palette and paint in the Viewport. Tick **Solid** for ground, **One-way**
   for platforms you can jump up through, **Hazard** for spikes. The flags belong to the tile,
   so every copy shares them.
5. **Add > Player**. Set its size, move speed, jump speed and gravity. Add a jump sound and a
   hurt sound if you have them.
6. Select the player and tick **Collision** above the Viewport to see the boxes.
7. **Add > Collectible**, **Hazard** and **Level exit**, and drag them into place. An exit can
   require every collectible, and names the scene it opens ("(restart this scene)" by default).
8. Select the player and **Add component > CameraFollow** to scroll with it.
9. **Add > Text** for a score. Tick **Fixed on screen (HUD)** on things that must not scroll.
10. **Play**, then **Build and Run**.

A moving platform is an entity with a sprite and a **Mover** component. To animate a character,
use a sprite sheet and **SpriteAnimation**: columns, rows, frames per second and the first and
last frame of Idle, Run, Jump and Fall.

## A top-down RPG

The same pieces, seen from above. *Lantern Keeper* (the **Scripted 2D game** template) is a
small example of this kind.

1. Make a 2D scene with a tilemap. Mark walls and water **Solid**.
2. Add a **Player** and tick **Top down (no gravity)**.
3. Draw ground on a lower **Layer** than characters, and treetops or roofs on a higher one.
4. A doorway is a **Level exit** that opens another scene. Each building or region is one scene;
   only that scene's textures need to fit graphics memory.
5. A character to talk to is a sprite with a **Trigger** of kind **Script only** and **Needs the
   use button** ticked. The words are a disabled **Text** entity with a tag (say `hello`),
   shown by the script:

```c
#include "p2e/game.h"

/* Shows the text tagged "hello" for three seconds. */
static void talk(P2eWorld *w, P2eScript *self, int entered)
{
    uint32_t words;
    if (!entered) return;
    words = p2e_spawn(w, p2e_hash("hello"));
    if (words == P2E_NONE) return; /* already showing */
    self->state.i[0] = (int32_t)words;
    p2e_timer(w, self->entity, p2e_hash("hush"), 3.0f, 0);
}

static void hush(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == p2e_hash("hush")) p2e_despawn(w, (uint32_t)self->state.i[0]);
}

P2E_REGISTER({.name = "talk", .contact = talk, .event = hush});
```

Keep your own progress in the 64 variables (`p2e_set_var`): they survive scene changes and are
saved. Items, quests and dialogue are written as game data; see [Talking and quests](#talking-and-quests).
To keep an entity's position or its private script state, use **Saved** and **Saved state** in the
Inspector. Lantern Keeper's fireflies use these switches. After saving at the well and choosing
**Continue**, their positions and flight phases resume from the save. See [Saving](GAMEPLAY.md#saving).

## Starting from the RPG template

*The Quiet Bell* is a small finished role-playing game: a title screen, a village, a dungeon and
an ending, with two people to talk to, a quest, equipment, chests, a save, and combat that the
player picks at New Game (real time or turns). Choose **Role-playing game (sample)** in the New
Project dialog, or:

```text
p2cook new <folder> <name> rpg
```

Press Play. CROSS talks, opens and strikes, TRIANGLE opens the bag (where Save Game is) and
CIRCLE goes back. On the keyboard those are Space, V and X, and arrows or WASD move.

Where to change things:

| To change | Edit |
|---|---|
| Item names, the quest and its journal lines, what people say | **File > Game data...** (`data/game.p2data`) |
| Weapon, armor and tonic numbers | `kGear` in `scripts/rpg.c`; an item not listed there does nothing |
| Foe health, attack, defence and speed | `kFoes` in `scripts/rpg.c` |
| Maps, people, chests, doors and menus | the scenes in `scenes/` |
| Art and sound | replace the files in `assets/` |

Keep the meaning of the numbered variables listed at the top of the script, or old saves will
read wrongly. Opened chests and defeated foes are one bit each in a variable, so give each new
one its own number. The bag lists the first eight items held.

To play it with a friend, turn on the **Network** feature for the console and run its server on a
computer: see [co-op role-playing](MULTIPLAYER.md#co-op-role-playing-game). Every level
needs the disabled second player with the template's entity ID, `52b0000000000002`: make a new
level by copying one of the template's, which keeps it.

## Starting from the Racing template

*Sunspur Circuit* is a small finished racing game: a start menu, a countdown, three laps against
three computer drivers, results, and a best lap that is saved. All of its art and sound is
generated. Choose **Racing (sample game)** in the New Project dialog, or:

```text
p2cook new <folder> <name> racing
```

### Drive it

Press **Play**, then Enter to start (CROSS or START on a pad). On a pad CROSS accelerates, SQUARE
brakes and then reverses, the left stick or D-pad steers and CIRCLE is the handbrake. In the editor
use arrows or WASD, with Space for the handbrake. SELECT (Backspace) goes back to the menu.

Brake before the tight turns. A car that hits a wall hard stalls: no engine, brakes or steering
for three quarters of a second. That, and the walls taking speed, is what loses a race.

### Change the track

1. Open `data/track.txt` in the project folder. Each line is one `x z` point of the centre line,
   in metres. The lap starts at the first point and runs towards the second.
2. Move, add or remove points. A lap is 150 to 1000 m, turns need a radius of 11 m or more and
   two parts of the circuit must stay about 21 m apart. The cars start behind the first point,
   so keep the stretch that leads to it straight.
3. Close the scene in the editor, then run:

   ```text
   p2cook racetrack <folder>/project.p2proj
   ```

4. Open the project again. The road, walls, track points, scenery and starting grid follow the new
   line. A line that breaks a rule is refused with the place where it does, and the scene is left
   as it was.

The command replaces everything under the **Track (generated)** entity, so put your own scenery
elsewhere. Outside it the command moves only the four cars and the menu's camera. A changed track
forgets the saved best lap.

### Where else to change things

| To change | Edit |
|---|---|
| The opponents | each car's **Vehicle** component: **Skill**, **Top speed**, **Steering** |
| Your car | the Vehicle component of the car tagged `car0` |
| Number of laps | **Laps** in the scene settings, and the menu's "Subtitle" text, which names three |
| Countdown, stall, skid marks, results | `scripts/racing.c` |
| Art and sound | replace the files in `assets/` |

The best lap is saved to slot 0 when the results appear, or when you leave a race that set one.
Writing the card stops the picture for about half a second in PCSX2, which is why it is not done
during the race.

## A 3D scene

The **3D first-person** template shows all of this working.

1. **Scene > New 3D scene**. Click the empty Hierarchy to edit the scene itself: ambient light,
   sun colour and direction, fog colour, start and end, clear colour.
2. **Add > Cube** or import meshes. In **MeshRenderer** choose the mesh, texture and
   **Lighting**: *Unlit*, *Lit (sun and ambient)* for things that move, or *Baked (static)* for
   scenery. Baking writes the light, including point lights, into vertex colours.
3. Add **Collider** to floors and walls: *Mesh triangles* for static scenery, *Box* for moving
   things.
4. Add an entity with **FpsPlayer** (radius, height, step height, speeds), and a **Camera**.
5. A door is a Box collider with a **Mover**, opened by a **Trigger** of kind **Switch**.
6. Use fog to hide the far plane, and set **Hide past (m)** on small objects.

Large flat surfaces should be split into smaller triangles: the console interpolates fog and
colour per vertex and clips large triangles badly. **Baked** instances are split for you.

## Models from Blender

1. Model in metres. Keep it low: a few hundred triangles for a prop, a few thousand for a
   large piece of a level. Apply scale and rotation (Ctrl+A).
2. Give each material at most one base-colour image; other material maps are ignored. The
   importer merges all meshes of a file. A model may use
   [several textures](#a-model-with-several-textures): keep their UVs inside the image.
3. **File > Export > glTF 2.0** (`.glb` is simplest: one file). Include normals, UVs and vertex
   colours. For a character, include its armature, skinning and animations (below).
4. Drag the `.glb` onto the editor. The mesh appears in Assets, with its texture if it has one.

A model may have at most 65535 vertices. Vertex colours are a cheap way to add shading without
texture memory. For distant versions, model them yourself and set them under **Detail by
distance**: the engine does not simplify meshes.

### A model with several textures

A model whose materials use more than one base-colour image is drawn from one atlas that the
cooker builds. Nothing has to be prepared beyond the model:

1. Keep every UV inside the image (0 to 1). A texture that repeats across a face cannot go into
   an atlas.
2. Import the model, add a mesh entity and choose the model, or double-click it in Assets with the
   entity selected. **Texture** reads **None (the model's own)**. Choosing a texture instead draws
   the whole model with that one.
3. Right-click the model in Assets to choose the atlas's format, as for a texture. The atlas is at
   most 512x512 (up to 1 MiB in full colour), so **Auto** or **Indexed 8-bit** is usually worth it.
4. Four 256x256 images fill the atlas. More, or larger, ones are halved, and the cooker says so.

The warnings say when a model is drawn without its textures and why: UVs outside 0..1, a
**Baked** renderer with **Tiling (m)**, an image that cannot be read, or an atlas that does not fit
in graphics memory beside the rest of the scene.

### An animated character

1. Use one armature with at most 32 bones, and keep the mesh near 1000 vertices. Give each vertex
   at most two bone weights (**Weights > Limit Total** with 2), or cooking does it for you.
2. Name each action after what it is, such as `idle` and `walk`, and export the actions as
   separate animations. Animate rotation and location only, not scale.
3. Import the `.glb`, add a mesh entity and choose the character as its mesh. It gains a **Skin**
   component; pick the first clip there.
4. Press **Play** to see it move. The scene view shows the bind pose.
5. Change clips from a behaviour:

```c
#include "p2e/game.h"

static void walker(P2eWorld *w, P2eScript *self, float dt)
{
    const int moving = (p2e_input(w)->buttons & P2E_PAD_UP) != 0;
    (void)dt;
    p2e_skin_play(w, self->entity, p2e_hash(moving ? "walk" : "idle"), 0.2f, 1);
}

P2E_REGISTER({.name = "walker", .update = walker});
```

6. **A sound on each footstep.** In the Skin component press **Add event** twice, name both
   `foot`, choose the `walk` clip and set the times at which a foot lands. The character's script
   gets them in `event` ([example](GAMEPLAY.md#animation-events)).
7. **A sword in the hand.** Add the sword's mesh as a child of the character, and choose the hand
   under **Attach to joint**. Its Transform3D is now measured from the hand; set it while playing
   the clip you care about, or in the stopped view's bind pose.
8. **A walk that moves.** If the walk clip travels forward, tick **Root motion** and move the entity
   by [`p2e_skin_root_motion`](GAMEPLAY.md#root-motion) from its script.

The limits and what is refused are in [GAMEPLAY.md](GAMEPLAY.md#skeletal-animation).

## PS2-friendly textures

Graphics memory is 4 MiB; after the screen buffers about 1.27 MiB is left for one scene's
textures and palettes.

- Sizes are powers of two from 8 to 512; other sizes are resized with a warning.
- Right-click a texture in Assets to choose its format. **Auto** makes it smaller only if no
  pixel changes; **Indexed 8-bit** (256 colours) and **Indexed 4-bit** (16) reduce the colours.
- Memory is used in 8 KiB pages. A 256x256 texture takes 256 KiB in full colour, 64 KiB with
  256 colours, 32 KiB with 16.
- Several small sprites in one sheet waste less than one texture each.
- There are no mipmaps: avoid fine detail on surfaces seen from far away.
- Transparency: **Cutout** is cheaper than **Alpha blend**, and large blended areas over each
  other are the quickest way to lose frame rate.

Select a model in **Assets** or a mesh entity in **Hierarchy** to see **Model materials** in
the Inspector. The cooked image cost belongs to the entity's texture or the model's atlas, so
materials sharing an atlas share that allocation. With a skinned entity selected in the Scene
view, use **Animation clips > Preview** and drag **Time** to scrub. Set the starting clip and
speed in **Skin**. Review model warnings in the Inspector or **PS2 Budget > Warnings**.
Unused-clip warnings look for authored scene references and literals in project C sources.
A script can also choose a clip through a computed hash.

The **GS** tab of the PS2 Budget window lists every texture and can apply the lossless formats.

## Check collision and navigation

In the 3D Scene view, turn on **Cooked collision and navigation** to see the static triangles
and moving boxes in blue and the walker's connected floor grid in green. The 2D **Collision**
toggle shows the cooked tile flags. **Check level** reports the grid and shape limits, missing
spawn floor, entities embedded in collision, and floor regions outside the spawn grid.
**Show** selects or frames a result. With a cooked navigation grid, turn on **Path probe** and
click two floor points. A yellow line shows the runtime waypoints when the search finds a path.

## Inspect network replication

Enable **Network** in an Arena, RPG or Racing project and open **Play > Network replication
inspector**. Read the snapshot size and per-client and server output for each supported seat
count. The figures are UDP payload bytes at the game's snapshot rate. Arena and co-op use the
upper bound for changed entries. Racing uses the export's default of zero computer cars.
Expand **Snapshot fields** to see the full message. The same window shows server counters during
**Play with N clients** once the server reports statistics.

## Music and sound effects

- Import PCM WAV, 8 or 16 bit, 4000 to 48000 Hz. Stereo becomes mono.
- Effects live in sound memory (1.5 MiB). 22050 Hz is usually enough and halves the size.
- Scene music: select nothing, then set **Music** in the Inspector. A looping track too large
  for sound memory is streamed from the game's device.
- Effects: the sound fields on **Player** and **Trigger**, or `p2e_play_sound` from a script.
- 16 effects can play at once. With all busy, a new one takes the voice of the lowest priority,
  the oldest among equals, or is dropped if they all matter more. Scripts can set volume, pan,
  priority, a world position and the effects and music volumes: see
  [Sound](GAMEPLAY.md#sound).
- Loops: for an engine, wind or an alarm, select the sound in the Assets panel, tick **Loops** in
  the Inspector and start it with `p2e_loop_sound` or `p2e_loop_sound_at`. The handle it returns
  changes its volume, position and pitch, and stops it: see [Loops](GAMEPLAY.md#loops).
- Between scenes with different music, the old tune fades out and the new one in over each scene's
  **Fade (s)**.

## Gameplay logic

Write behaviours in `scripts/*.c`, register them once with `P2E_REGISTER`, and attach them with
a **Script** component. The full API, the callbacks and the limits are in
[GAMEPLAY.md](GAMEPLAY.md).

Three habits matter on this machine:

- Keep state in `self->state` or the variables, never in `static` variables.
- Reuse objects: give a group of disabled entities one tag (**Make a pool of 8** on an entity)
  and use `p2e_spawn` and `p2e_despawn`. There is no memory allocation.
- Do work on events and timers, not every frame for every entity.

## A level larger than memory

For a 3D level whose meshes and textures do not fit at once, split it into
[sectors](GAMEPLAY.md#world-sectors).

1. Add an empty entity at the centre of a room or district, give it a **Sector** component and
   set **Half size** so that the box holds the places the camera will be while the room is seen.
2. Drag the room's entities onto it. Static collision is always present, whether it is inside or
   not.
3. Set the **Unload margin** so that neighbouring rooms stay loaded together where the player
   crosses between them, and so that a room is not dropped by taking two steps back.
4. Leave **Resident sectors** at 2 unless three rooms can be seen at once.
5. In the Scene view every sector is shown, with its box; the box of the selected one is drawn
   with its margin too. The Game view and Play show what the console would have.
6. Open the **PS2 Budget** window: each sector's size is listed. Every slot is as large as the
   largest sector, so even them out.

Meshes and textures used by two sectors stay in memory with the scene. A read takes a few frames
while the game goes on, so put the boundary far enough ahead that the content is there before it
is seen, or pin the sector from a script.

## Smoke, sparks, a sky and scorch marks

Start from a first-person project.

1. **A sky**: import a panorama twice as wide as it is high (512x256 is plenty), select nothing,
   and choose it under **Sky** in the Inspector.
2. **Smoke**: add an empty entity, then **Add component > Particle emitter**. Give it a soft
   round texture with alpha, a rate of 15, a lifetime of 3 s, a speed of 0.5 m/s, a spread of
   20 degrees, a gravity of -0.2 so that it rises, sizes 0.3 to 1.2 and an end color with alpha
   0. The Scene and Game views show it while you work.
3. **Sparks**: a second emitter with **Additive** on, a rate of 0, gravity 6, speed 4, spread
   60. A script calls `p2e_emit` when something should spark.
4. **Scorch marks**: add an entity with a Mesh renderer, choose the **Quad (built-in)** mesh and
   a mark texture with alpha, set the material to alpha, disable it, tag it `mark` and use
   **Make a pool of 8**. The script in [marks on surfaces](GAMEPLAY.md#marks-on-surfaces) puts
   them where shots land.

The **PS2 Budget** window counts the emitters and particles of the largest scene.

## A race

Start from a first-person project with the **Vehicles** feature on, and delete its player.

1. **Ground and walls**: large cube meshes with mesh colliders.
2. **A car**: add a cube, scale it to 1.4 x 0.7 x 2.2, set it on the ground (y = 0.5) facing -Z,
   delete any collider and **Add component > Vehicle**. It is driven by the pad.
3. **Track points**: add empty entities on the ground around the lap and give each a **Track
   point**; they number themselves in the order you add them. Tick **Checkpoint** on a few, so that
   no shortcut skips them all. Point 0 is the line: put the car just behind it. Set **Laps** in the
   scene settings.
4. **The camera**: select the camera and **Add component > Chase camera**; it follows the pad's
   car. Press **Play** and drive with the arrows or WASD.
5. **Opponents**: copy the car and set **Driver** to Computer, with a **Skill** between 0.6 and 1.
6. **A countdown**: put the script in [vehicles and races](GAMEPLAY.md#vehicles-and-races) on any
   entity. Show `p2e_vehicle(w, car)->lap` and `place` in a Text from another.

## Menus

A menu is a scene with **Text** entities. Create two enabled labels, New Game
above Continue, and give both the tag `title-item`. Put New Game first in the
scene's entity order. Attach this behaviour to a separate controller entity
and set its scene reference to the first level.

```c
#include "p2e/game.h"

static void menu(P2eWorld *w, P2eScript *self, float dt)
{
    static const uint8_t highlight[4] = {255, 214, 96, 255};
    const uint32_t tag = p2e_hash("title-item");
    const uint32_t chosen = p2e_menu_update(w, tag, highlight);
    (void)dt;
    if (chosen == P2E_NONE) return;
    if (chosen == p2e_find(w, tag, P2E_NONE)) p2e_load_scene(w, self->ref);
    else p2e_request_load(w, 0);
}

P2E_REGISTER({.name = "menu", .update = menu});
```

The top label takes focus when the scene starts. The d-pad moves focus and
wraps at the ends. CROSS chooses the highlighted item. You can use the built-in
bitmap font or an imported TrueType font. See [Text and fonts](GETTING_STARTED.md#text-and-fonts)
and [Menu focus](GAMEPLAY.md#menu-focus).

## Talking and quests

Someone gives the player a key and a task.

1. Open **File > Game data...**. On **Items**, add one; name it `key`, title `Old key`. On
   **Quests**, add one; name it `errand` and write `Open the gate.` as its stage.
2. On **Dialogues**, add one and name it `guard`. In its first node set the speaker `Guard` and
   the text `The gate is shut. Will you open it?`. Add a choice `I will` with two effects: **Give
   item** `key`, count 1, and **Set quest stage** `errand`, stage 1. Add a second choice
   `Not now`. Both lead to **End**. Press **Save data**.
3. In a 2D scene, add **Text** entities with the texts `{ds}`, `{dt}`, `{d1}`, `{d2}`, `{j1}` and
   `{n1}`, one below the other. Give the `{d1}` and `{d2}` entities the tag `answer`.
4. Add a controller entity with this behaviour:

```c
#include "p2e/game.h"

static void guard(P2eWorld *w, P2eScript *self, float dt)
{
    static const uint8_t highlight[4] = {255, 214, 96, 255};
    (void)dt;
    if (!p2e_dialogue_open(w)) {
        if (p2e_pressed(w) & P2E_PAD_SQUARE) p2e_dialogue_start(w, self->entity, p2e_hash("guard"));
        return;
    }
    const uint32_t tag = p2e_hash("answer");
    const uint32_t chosen = p2e_menu_update(w, tag, highlight);
    if (chosen != P2E_NONE) p2e_dialogue_choose(w, chosen == p2e_find(w, tag, P2E_NONE) ? 0 : 1);
}

P2E_REGISTER({.name = "guard", .update = guard});
```

Press Play, then SQUARE to talk and CROSS to answer. Accepting adds the journal line and the key.
To offer the task only once, give the first choice the condition **Quest stage is** `errand`,
**Not started**. The script then has one answer left to show on a second visit, so disable the
spare text with `p2e_despawn` as `tests/fixtures/dialogue/project/scripts/keeper.c` does. That
project also shows equipping, saving, loading and `P2E_EVENT_DIALOGUE_END`. See
[Items, quests and dialogue](GAMEPLAY.md#items-quests-and-dialogue).

## Saving memory

Open **PS2 Budget > Memory** first: it shows what is used and by what.

1. Textures: use indexed formats; remove unused colours; make backgrounds tile rather than large.
2. Sound: lower the sample rate; shorten loops; let long music stream.
3. Scenes: split a large level into several. The data resident in memory plus one scene must fit
   9 MiB.
4. Meshes: fewer vertices, and hide small distant objects.

## Hardware limits

| Resource | Console | Engine's limit |
|---|---|---|
| Main memory | 32 MiB | Loaded game data 9 MiB, scene state 512 KiB |
| Graphics memory | 4 MiB | About 1.27 MiB of textures per scene |
| Sound memory | 2 MiB | 1.5 MiB of effects |
| Entities | | 2048 per scene, 256 scripted |
| Collision | | 16384 static triangles, 64 moving boxes per scene |
| Tilemaps | | 8 per scene, 256x256 cells each |
| Levels of detail | | 2 per mesh, made by you |
| Skinned characters | | 16 and 12288 vertices per scene, 32 joints, 16 clips each |
| Animation events, attached entities | | 8 per character, 16 per scene |
| Game file | | 256 MiB |

Speed has no fixed limit; measure it. See [PLATFORMS_AND_TIPS.md](PLATFORMS_AND_TIPS.md).

## Deploying to a console

1. **Build > Export game folder...** (or `p2cook export <project.p2proj> <folder> --elf
   <game.elf>` after a build).
2. Copy the files (four, or five with `NETWORK.CFG`) into one folder on a FAT32 USB stick, onto a memory card with your
   file manager, or onto an MMCE device's SD card (untested on any such device).
3. Start `GAME.ELF` from your launcher. Keep `GAME.PAK` beside it.
4. Saves go to the memory card in slot 1.

The first time, use the test package and record sheet in
[HARDWARE_VALIDATION.md](HARDWARE_VALIDATION.md). No console result exists yet.

## Foundry Circuit arena

Choose **Arena shooter (sample)** in the editor's New Project dialog, or create it on the command line.

```text
p2cook new <folder> <name> arena
```

Open `project.p2proj` and choose **Play**. Use the left stick to move, the right stick to look
and Cross to jump. R1 fires. L1 or Triangle switches between Arc, a fast hitscan weapon with
unlimited shots, and Pulse, a slower launcher with limited ammunition. Walk into a glowing
charge to replenish Pulse. The deck stairs give you a higher firing position. Each drone scores
its own kills and the first side to five wins. Press Start on the result screen to play again.
In desktop Play mode, WASD moves, the arrows look, Space jumps, F fires, V switches and Enter restarts.

Change the level in the editor and edit `scripts/arena.c` to tune the weapons and bots. Keep
**Navigation grid** enabled when cooking changes to the arena.

### Play it from a PlayStation 2

Turn on the **Network** feature, run the dedicated server on a computer, and set its address in
`NETWORK.CFG`. The console then plays as one of two to four players. The steps, with the PCSX2
settings, are under [PlayStation 2 client](MULTIPLAYER.md#playstation-2-client).


## Playtest and host a two-player arena

1. Create an **Arena** project and enable **Network** in **Project features**.
2. Choose **Play â†’ Play with 2 clients**. Switch between the two client windows to try
   movement and aiming. The **Network playtest** panel reports the server's lobby state,
   seated players, and tick time as the match starts.
3. Click **Stop** in the panel, then choose **Export... â†’ Dedicated server folder...**. Select
   an empty folder and follow the generated `README.txt` to run the server separately.
4. To let another machine join, follow the [hosting instructions](MULTIPLAYER.md#export-and-host-a-dedicated-server)
   and give the other player a build using the same cooked game.

## Playtest and host a networked race

1. Create a **Racing** project and enable **Network** in **Project features**.
2. Choose **Play â†’ Play with 2 clients**, **Play with 3 clients**, or **Play with 4 clients**.
   The **Network playtest** panel shows how many players have taken their seats, the race
   state, and the server's tick timings. After the countdown, use W to accelerate, S to
   brake, A and D to steer, and Space for the handbrake in the focused client.
3. Click **Stop**, then choose **Export... â†’ Dedicated server folder...**. Select an empty
   folder and run the packaged racing server as described in `README.txt`.
4. In `server.cfg`, set `players` and `min_players` for the people joining the race. Set
   `ai` to fill spare grid positions, up to four total cars, and use `grace` to adjust
   how long other cars have to finish. See [networked racing](MULTIPLAYER.md#networked-race)
   for the remaining match settings.
