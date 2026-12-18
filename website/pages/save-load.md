# Test save and load in Lantern Keeper

Mercury saves a small, defined set of state: the 64 game variables, held items, equipment, quest stages and the
current scene. Positions, script state and spawned entities are saved only for the entities and
prefab slots you mark "Saved" or "Saved state" in the Inspector (see
[Gameplay programming](gameplay.html#saving)); everything else is rebuilt by scripts from variables when a
scene starts. In this walkthrough you save and load in the Lantern Keeper sample, find the
files, and make a new object survive a load.

Use a fresh **Scripted 2D game (sample)** project and a disposable slot.

## 1. How saving works

| Item | Detail |
|---|---|
| Request | `p2e_request_save(w, slot)` / `p2e_request_load(w, slot)`; slots 0 to 2 |
| Timing | The platform acts after the step; the result arrives as an event |
| Result | `P2E_EVENT_SAVED` (value `P2E_SAVE_OK`, `P2E_SAVE_EMPTY`, `P2E_SAVE_CORRUPT`, `P2E_SAVE_NO_DEVICE`, `P2E_SAVE_FULL`) or `P2E_EVENT_NOT_LOADED` |
| Where, desktop | `.build/saves/` inside the project |
| Where, PS2 | memory card slot 1, folder `P2E-` plus the game ID in hex |
| Safety | Each slot is two files written alternately, so a failed write leaves the previous save |
| Size | at most 2 KiB |

## 2. Make some progress and save

1. Create the project and press **Play**.
2. Choose the first title entry to start a new game.
3. Light one lantern or two by walking onto them. The counter in variable 0 rises.
4. Walk to the well. It calls `p2e_checkpoint`, then `p2e_request_save(w, 0)`. A message flashes.
5. Press **Esc**.

## 3. Find the file

1. Open the project folder in your file manager. Open `.build/saves/`.
2. You should see two files for slot 0. They are the alternate copies; do not edit them.

If the folder does not exist, you did not reach the well, or the project folder is read-only.

## 4. Load it

1. Press **Play** again. The state starts from the beginning: variables are zero.
2. At the title choose the second item. The script calls `p2e_request_load(w, 0)`.
3. The garden restarts at the saved scene. The lanterns you lit are lit again: each lantern's `start` callback
   reads its variable (`3 + param[0]`) and sets its clip.
4. The gate opens at start if three are lit.
5. With no save the title flashes a "no save" message and does nothing else. That message is the script's reaction to
   `P2E_EVENT_NOT_LOADED`.

## 5. Make a new object survive a load

Suppose you add a chest the player can open once.

1. Pick an unused variable, for example 20. Use 0 for closed and 1 for open.
2. In its contact callback set the variable and play the animation:

```c
static void chest_contact(P2eWorld *w, P2eScript *self, int entered)
{
    if (!entered || p2e_var(w, 20)) return;
    p2e_set_var(w, 20, 1);
    p2e_play(w, self->entity);
}

static void chest_start(P2eWorld *w, P2eScript *self)
{
    if (p2e_var(w, 20)) p2e_despawn(w, self->entity);   /* already opened */
}
```

3. Register `chest` with `.start` and `.contact`. Give the entity a **Trigger** of kind **Script only**.
4. Open it, save at the well, stop Play, start again, load. The chest is gone because its `start` checks the
   variable.

Mistake: disabling the object in `contact` without recording it. After a load the scene restarts from its
authored state and the object returns.

## 6. Changing a game that already has saves

- Changing the order of variables or removing a scene breaks existing saves.
- Renaming the project does not. The `id` in `project.p2proj` names the save data.
- Items and quests are found again by ID. A removed one is dropped; a count above a lowered maximum is cut; a
  quest saved at a stage that no longer exists starts over.

## 7. Save at deliberate points

A memory-card write stalls the game: about 0.6 seconds for the first one in PCSX2. Save at a well or a
door, not each frame.

## Common mistakes

| What you see | What to check |
|---|---|
| Load does nothing | The slot is empty, so the title flashes "no save"; save first. |
| Lanterns come back dark | Their `start` does not read the variable. |
| A spawned entity vanishes | Mark its pool slot "Saved", or derive it from variables in `start`. |
| `P2E_SAVE_NO_DEVICE` on PS2 | No memory card in slot 1. |
| Script state resets | `self->state` and C statics are not saved. |

## Verification

**Verified with** Mercury source at `f63a6a9`: generated and cooked the gameplay template (exit 0, 150 KiB
`GAME.PAK`). The save rules are quoted from the gameplay guide and `p2e/save.h`. The save and load runs in
this page's sections 2 to 5 and the chest were not rerun interactively. Save and load were tested in the
PCSX2 emulator only where PS2 checks exist; not yet run on a console. Save format details belong to the
project-formats page and are being reconciled separately.

## Next

[Show items in an RPG bag](rpg.html) or [dialogue, quests and inventory](dialogue-quests-inventory.html).
