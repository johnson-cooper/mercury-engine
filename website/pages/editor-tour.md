# Tour of the editor

![The editor with a platformer open](img/platformer.png)

## The welcome window

![The welcome window](img/welcome.png)

Start here: type a name, choose an empty folder, pick a template and press **Create**, or
**Open project file...** for a `project.p2proj` you already have. The templates are complete
games; taking one apart is the quickest way to learn.

## Windows

| Window | What it is for |
|---|---|
| **Hierarchy** | Everything in the scene. **Add** creates objects; right-click one for children, duplicate, delete, prefabs and pools. |
| **Viewport** | The scene (to edit) or the game (to play). **2D** switches view; **Frame** recentres. |
| **Inspector** | The selected object's components. With nothing selected, the scene's own settings: music, fade, light and fog. |
| **Assets** | Your textures, models and sounds. Drag files in, or **Import...**. Right-click a texture to choose its format. |
| **Console** | What happened: imports, build output, script errors. |
| **PS2 Budget** | Warnings, memory, and the timings the running game reports. |

**Help > Set up tools** says whether PS2Build and the other things the editor needs are there,
and installs what is missing when you ask. It opens by itself at startup if something is.

![The setup window](img/setup.png)

Drag tabs to rearrange windows, close what you do not need, and reopen it from **View**.
**View > Layout** has ready-made arrangements and saves your own; **View > Theme** has Graphite,
Midnight, Light and High contrast.

![The light theme](img/light.png)

## The toolbar

**Save**, **Undo** and **Redo** on the left. **Play** runs the game inside the editor. **Build
and Run** compiles it for PS2 and starts it in PCSX2. **Export...** writes a game you can hand
to someone. The status bar at the bottom shows the scene's cost in graphics memory, sound memory
and file size as you work.

## Models and animation

Select a model or mesh entity to see its glTF materials, shared images and cooked texture cost.
On a skinned entity, open **Animation clips** to see frame and bone counts and preview or scrub
the pose in the Scene view. The Inspector and **PS2 Budget** list model warnings.

## Collision and navigation

Turn on **Cooked collision and navigation** in the Scene view to see the collision shapes and
the walkable grid the game uses. **Check level** reports blocked starts, missing floor and
disconnected regions. Use **Path probe** to pick two floor points and see the runtime path.

## Shortcuts

| Keys | Action |
|---|---|
| Ctrl+S | Save the scene |
| F5 | Build and Run |
| Esc | Stop Play |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+D, Del | Duplicate, delete |
| W, E, R | 3D: move, rotate, scale |
| V, B, E, R | 2D: select, paint, erase, fill rectangle |
| Right drag, wheel | Turn or pan the view, zoom |

## Your work is looked after

The editor autosaves beside each scene every 30 seconds and before Play, and offers the autosave
when you reopen after a crash. It keeps a log (**Help > Open the log folder**) and says at start
if the last run did not close normally.


## Network playtest

![The Network playtest panel showing four seated racing clients and server tick times](img/racing-playtest.png)

Enable **Network** in an Arena, RPG or Racing project and choose **Play → Play with 2 clients**.
The editor cooks the startup scene, starts a local dedicated server, and opens each client
in its own window. Racing and arenas with four seats also support three or four clients.
The **Network playtest** panel shows the lobby state, seated players, tick time, and recent
process output. Select **Stop** there to end the session.

Open **Play > Network replication inspector** to see what each snapshot carries, its byte
cost at each supported client count, and the PS2 receive limits. Available server counters
appear in the same window during a playtest.

To host separately, use **Export... → Dedicated server folder...** and choose an empty folder.
The generated README explains how to run the server and open its UDP port for other players.
