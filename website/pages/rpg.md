# Start The Quiet Bell

The Quiet Bell is the role-playing sample. Reedwater's bell has lost its clapper. A villager named
Anwe asks you to find it, a trader named Tobin sells a coat or tonics, and the Mire King holds the
clapper at the bottom of the Sunken Vault. The project has a village, a vault, an ending scene, six
items, one quest, seven conversations, and two ways to fight: real time and turn-based. In this
walkthrough you play it through, read how its data is stored, edit a line of dialogue and an item,
cook it and check its budget.

You need the Mercury editor. Use a fresh project so you can compare your edits with the stock game.
All the editor steps run in desktop Play. The last part uses the cooker.

![The village of Reedwater in the Scene view](img/rpg.png)

## 1. Make a practice copy

1. If a project is open, choose **File > Close project**. The **Projects** window returns.
2. Type **Reed Practice** as the name and browse to an empty folder.
3. Select **Role-playing game (sample)** and click **Create**.
4. Look at the **Hierarchy**. The village scene lists its ground tilemap, the player, villagers,
   doors, and text entities used for the dialogue box and the bag.
5. Press **Ctrl+S**. The project has four scenes: `scenes/main.p2scene` (the title),
   `scenes/village.p2scene`, `scenes/vault.p2scene` and `scenes/ending.p2scene`.

From a terminal the same project is made with an empty destination folder:

```text
p2cook new reed-practice "Reed Practice" rpg
```

Open `reed-practice/project.p2proj` with **Open project file...**. Both routes give the same files:
`scenes/`, `scripts/rpg.c`, `data/game.p2data` and `assets/`.

## 2. Play the first ten minutes

1. Press **Play**. The title scene shows rows for the two rule sets and a title row. Move the
   selection with the arrow keys or the d-pad and press **Enter** (Cross on a pad) on a rule set.
   The rules row picks real time; the other picks turns. Pick **real time** first.
2. The village opens. Walk with the arrows or **WASD**; the player moves on both axes and the
   camera follows. Walk into a wall or building to confirm the tiles marked Solid block you.
3. Walk up to a villager and press **Space**. A conversation opens and the Text entities show the
   speaker and the line. Press **Space** again to advance a line. When a line has choices,
   choose with the arrows and press Space.
4. Press **V** to open the bag. The bag shows the first eight items you hold. Your starting
   kit is a Reed knife (equipped) and one Salt tonic. Press **X** to close it.
5. Talk to **Anwe** first. Anwe's conversation offers the quest. Open the bag again: the quest
   journal line appears under the items. Quest stage 0 is not started, 1 to the last stage is under
   way, and 255 is done.
6. Talk to **Tobin**. His offer lets you take a coat or tonics. Accept and open the bag; the item
   count changes. Take the item the offer gives and check whether it equips.
7. Walk to the vault door and step through. The vault scene loads with a fade.
8. In real time rules, a foe closes in and hits you. Press **Space** to strike when it is
   adjacent. Defeat the crabs and moths. If your health reaches 0 you return to the village with full
   health, as the sample's script describes.
9. In turn rules (start a new game and choose the other row), touching a foe opens a choice of attack,
   item, or flee. Pick **item** and use the Salt tonic to see health refill.
10. Reach the Mire King. Defeat him and take the Bell clapper. Bring it to Anwe to finish the
    quest, which loads the ending scene.
11. Press **Esc** to return to authoring.

## 3. Look at how the game is stored

The RPG keeps everything a save needs in four places: the numbered variables, the items you hold,
your equipment and the quest stage. Positions and script state are not saved.

1. Choose **File > Game data...**. The window lists **Items**, **Quests** and **Dialogues**.
2. Open **Items**. Select **Reed knife**. You see its `id`, its `name` (`reed_knife`, at most 31
   characters), `title`, `description`, `max_count` (1 to 255) and `slot` (`weapon`).
3. Open **Quests** and select **The Quiet Bell**. It lists one to eight stage texts, the journal
   text for each stage.
4. Open **Dialogues** and select `anwe_offer`. The conversation is up to 64 nodes. Each node has a
   `speaker`, `text`, up to two effects, up to four choices, and a `next` node number. Choices can
   have up to two conditions and two effects.
5. A condition or effect names a `kind`, a `target` and a `value`. Examples: condition `item_at_least`
   targets an item ID; effect `set_stage` targets a quest ID; effects `set_var` and `add_var`
   target a variable 0 to 63.

Keep an item's or quest's ID when you rename it. Saves refer to IDs, and the name is only what the
script hashes.

## 4. Change a line of dialogue

1. In **Game data...**, open **Dialogues** and select `tobin_offer`.
2. Select its first node and change the `text`. Keep it under 127 bytes; strings are limited to that
   length and the whole file to 32 KiB.
3. A record with an error shows the error beside it. The data can be saved unfinished and the editor's
   preview runs without it, but building or exporting fails until it is fixed.
4. Close the window. Press **Ctrl+S**.
5. Press **Play**, start a new game, and talk to Tobin. The new text appears. If it does not, check
   that you edited `tobin_offer` and not `tobin_early` or `tobin_after`; Tobin has three
   conversations that depend on the quest stage.

## 5. Change an item

1. In **Game data...**, select **Reed knife**. Change its `description`.
2. Select **Tide spear** and note its `slot` is `weapon`. Items share one slot per kind: equipping a
   second weapon replaces the first.
3. Do not change an item's `id`. If you remove an item that saves refer to, the engine drops it
   from the save when it loads. If you lower `max_count` below a saved count, the count is cut.
4. Play, open the bag with **V** and read the new description.

## 6. Check the data limits

| What | Limit |
|---|---|
| Items, quests, dialogues | 128, 32, 64 |
| Dialogue nodes | 64 each, 512 in all |
| Choices per node | 4 |
| Quest stages | 1 to 8 |
| Strings | 127 bytes each, 32 KiB in all |
| Save | 2 KiB, three slots |
| Bag rows shown | 8 |

The cook fails when you exceed one. The error names the record.

## 7. Cook and check

Run these from the directory that holds the project folder:

```text
p2cook budget reed-practice/project.p2proj
p2cook cook reed-practice/project.p2proj reed-practice/GAME.PAK
```

On the stock project the budget reports 112 KiB of GS textures (plus 8 KiB palettes), 193 KiB of
SPU2 samples, 286 KiB loaded data, a 288 KiB `GAME.PAK` and an 18 KiB scene arena, and lists the
four scenes' first frames. The cook ends with `Game data` among the entries; your edited dialogue is in
that entry.

## 8. Try two players

The RPG has two network seats. Enable **Network** under **File > Project features**, then **Play > Play
with 2 clients**. See [Playtest and host a networked game](host-game.html). In a party, who opens a
conversation or the bag leads it; at 0 health a player lies where they fell until the other stands beside
them and presses Cross.

## Common mistakes

| What you see | What to check |
|---|---|
| Dialogue does not change | You edited another conversation; Tobin has three. |
| Old saves load wrong data | Variables, scene order or an item ID changed. Keep the numbered variables and chest and foe bits when you want old saves to load. |
| The bag shows only part of your items | It lists the first eight held. |
| Export refuses | **Game data...** shows an error beside a record. Fix it, save, retry. |
| Space does nothing near a villager | Walk closer; the script picks the nearest enabled tagged entity within reach. |
| Edited C has no effect in a network playtest | The supplied host binaries contain the stock behaviours. |

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated,
cooked and budget-checked the RPG template, and captured the first frames of rpg in the installed editor's
Play mode. The budget figures in section 7 were produced for this page with the built `p2cook` at the
integration commit (exit 0). The in-game button sequences and the dialogue edit were not rerun
interactively for this page; they follow the sample's script and the game-data format. PS2 runtime coverage is
tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in
the PCSX2 emulator only; not yet run on a console.

## Next

[Host a co-op session](host-game.html), or read how quests and dialogue are scripted in
[dialogue, quests and inventory](dialogue-quests-inventory.html).
