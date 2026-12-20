# Build a menu and HUD

A menu is a set of entities with a shared tag that a script moves a highlight across. A HUD is a Text
entity fixed to the screen that shows a game variable. In this walkthrough you change a title menu entry,
add a new one, and put the lantern counter on the screen of Lantern Keeper.

Use a fresh **Scripted 2D game (sample)** project (see [Build on Lantern Keeper](top-down.html) step 1).

## 1. See how the menu works

1. Open the title scene (`scenes/main.p2scene`). In the Hierarchy, find the two menu entries.
2. Select the first one. Its tags include `title-item`. Select the second; it has the same tag.
3. Select the entity that carries the Script component with behaviour `menu`. Its `ref` is the garden scene.
4. Open `scripts/lantern.c`. The menu behaviour calls `p2e_menu_update(w, p2e_hash("title-item"), highlight)`
   once per step.

How `p2e_menu_update` works: it considers the first 32 enabled entities with the tag, in entity order. With
no focus it starts at the topmost, then leftmost, then lowest entity index. A d-pad press picks the
candidate with the smallest distance along the direction plus twice the distance across it; with none in that
direction it wraps. Cross returns the focused entity and queues `P2E_EVENT_ACTIVATE`. The highlight RGBA
replaces the item's text colour. Holding a direction moves once.

## 2. Change a label

1. Select the first menu entry. In **Inspector** find its **Text** component and change the text to
   **Begin**.
2. Leave its tags alone.
3. Press **Play**. The entry reads **Begin**. Move the highlight with the arrows and press Enter. The
   action is unchanged because the script picks the entity by tag and order, not by its text.
4. Stop Play with **Esc**.

## 3. Add a third entry

1. Duplicate the second entry (**Ctrl+D**) and move it down with the Scene view **W** tool so it
   sits below the other two, with room for the highlight.
2. Change its text to **Credits**.
3. It keeps the tag `title-item`, so the menu now includes it. Its position in entity order is after
   the others.
4. In `scripts/lantern.c`, the menu code treats the first item as new game and everything else as
   continue. For a real action, change the `else` branch:

```c
    const uint32_t first = p2e_find(w, tag, P2E_NONE);
    const uint32_t second = p2e_find(w, tag, first);
    if (selected == first) {
        /* new game, as in the sample */
    } else if (selected == second) {
        p2e_request_load(w, 0);
    } else {
        p2e_set_var(w, 10, 1);   /* Credits: a variable a text or scene can react to */
    }
```

5. Play. Selecting Credits sets variable 10 to 1. Show it with `{v10}` in a Text entity.

Mistake: a Text entity alone only displays a label. A selectable entry needs the shared tag and the
script to act on it.

## 4. Add a HUD counter

1. Open the garden scene. In **Hierarchy** use **Add** to add a **Text** entity.
2. In its **Text** component tick **Fixed on screen (HUD)**. A fixed entity does not scroll with the world.
3. Set its text to `Lit: {v0}`. Variable 0 is the number of lanterns lit; `{v0}` to `{v255}` show a persistent variable, and `{ui:key}` shows a transient runtime UI binding set with `p2e_ui_set_int` / `p2e_ui_set_text` / `p2e_ui_set_progress`.
4. Place it in a corner with the Scene view **W** tool. Canvas pixels have +y down.
5. Play. Light a lantern and the number rises. Walk and the text stays where it is.

Add a second line: `Wins: {v1}` shows how many times you left through the gate.

## 5. Show a message and hide it

The sample's `flash` helper shows a disabled entity tagged `hint`, then hides it 1.5 seconds later.

1. Add a Text entity, tag it `hint`, fix it to the screen, set its text and untick **Enabled** so it starts
   hidden.
2. The exit script calls `flash(w, self, "hint")` when you try to leave early. Try the exit before lighting
   all lanterns in Play; the message appears for a moment.

This is the pooling mechanism: disabled entities are enabled by `p2e_spawn` and disabled again by
`p2e_despawn`.

## 6. Menu limits

| What | Limit |
|---|---|
| Items considered | first 32 enabled with the tag |
| Focus | one per world; cleared on a scene change; not saved |
| Fonts | the built-in bitmap font has no accented letters; use a TrueType font and a wrap width for long lines |

## 7. Cook

```text
p2cook budget lantern-practice/project.p2proj
```

Text entities add quads to a scene's first frame. After step 4 `scenes/garden.p2scene` reports more quads than
the stock 316.

## Common mistakes

| What you see | What to check |
|---|---|
| The new entry never highlights | It lacks the `title-item` tag, or it is disabled. |
| Highlight jumps oddly | Entries share a column; separate them with a clear vertical gap. |
| HUD scrolls away | **Fixed on screen (HUD)** is off. |
| `{v0}` shows literally | The token must be inside a Text component's text. |
| A hint never shows | The entity needs the tag the script spawns, and must start disabled. |

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: generated, cooked and
budget-checked the gameplay template and captured Play's first frames. The menu rules are quoted from the
gameplay guide and `lantern.c`. The label edit, the extra entry and the HUD were not rerun interactively for
this page. Tested in the PCSX2 emulator only where PS2 checks exist; not yet run on a console.

## Next

[Test save and load](save-load.html) or [UI and fonts](ui-and-fonts.html).
