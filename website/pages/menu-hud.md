# Build a menu and HUD

Use **Scripted 2D game (sample)** so you have a working title menu and a garden to modify.

## Steps

1. Inspect the title scene. Look at the tags on selectable entries and compare them with the menu behaviour in `scripts/lantern.c`.
2. Change the text shown on a menu entry while leaving its tag intact. In Play, move selection and activate it. Its label changes while its action stays the same.
3. Stop and open the garden. Add **Text** and tick **Fixed on screen (HUD)**. Use `{v0}` to display variable zero.
4. Play and move the player. The HUD stays in the same screen position as the world scrolls.

## Common mistakes

A text entity alone displays a label. Selectable entries need the tags and activation handling used by the menu behaviour.

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: cooked the gameplay template with both title and garden scenes, and captured the first frames of gameplay in the installed editor's Play mode. Interactive edits remain to be rerun. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Menu focus API](gameplay.html#menu-focus)
