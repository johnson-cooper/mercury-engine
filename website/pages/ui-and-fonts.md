# UI and fonts

Menus, HUDs and dialogue boxes are built from **Text** and sprite entities. There is no separate UI toolkit.

## Text components

1. Add a **Text** entity (or **Add > Paragraph** for a multi-line wrapped text box). Tick **Paragraph (multi-line)** in the Inspector to enter multiple lines (`Enter`), enable word wrap, and use up to 127 UTF-8 bytes even with the built-in bitmap font.
2. **Fixed on screen (HUD)** pins it to the screen. Otherwise it is a world entity.
3. Tokens: `{vN}` shows persistent game variable N (0 to 255), `{ui:key}` shows a transient runtime UI binding (`p2e_ui_*`), `{c}` collectibles collected, `{t}` the total. Dialogue and inventory tokens are
   `{ds}`, `{dt}`, `{d1}`..`{d4}`, `{j1}`..`{j4}`, `{n1}`..`{n8}`.
4. Alignment: left, centre or right. With a wrap width set, centre and right use the box; with 0 only explicit breaks count.
5. Line height is in canvas pixels.

## Fonts

| Choice | Behaviour |
|---|---|
| Built-in bitmap | Square uppercase glyphs; 31 bytes single-line, or up to 127 bytes with **Paragraph (multi-line)**, word wrap and alignment; no accented letters |
| TrueType | Import a `.ttf` you trust in **Assets**, select it in the Font picker |

A font used by a scene has one indexed atlas up to 256 by 256 pixels and 512 glyphs. The cooker packs the characters the scene
uses, including digits and minus where variables expand; a text with dialogue or item tokens gets every character in the game data.
Layout is left to right without kerning or shaping. Invalid characters show a question mark. The Game view uses the same layout
as the exported game. A malformed font can still crash the cooker or editor.

## Menus and runtime UI

Tag the entries and call `p2e_menu_update` (or `p2e_ui_menu_update` to restore focus across up to 16 remembered menu tags) each step.
Use `p2e_ui_set_int`, `p2e_ui_set_text`, `p2e_ui_set_progress`, `p2e_ui_bind_bar`, `p2e_ui_set_panel_visible`, and
`p2e_set_player_control` to drive HUDs and menus without spending persistent variables; see [Build a menu and HUD](menu-hud.html).

- **Capacities (per world arena, transient, zero heap):** up to **256** runtime UI bindings (`P2E_UI_BINDINGS`, 63-byte strings, O(1) hash lookup), **32** bound progress-bar sprites (`P2E_UI_BARS`), and **16** remembered menu focus tags (`P2E_UI_FOCUS_SLOTS`), occupying `23.4 KiB` of the `512 KiB` scene arena (`P2E_VARS = 256` persistent variables and `64`-byte script state remain separate).
- **Reclaiming slots:** remove individual bindings with `p2e_ui_remove_binding`, clear a panel's bindings together with `p2e_ui_clear_group` (dotted keys like `"shop.price"` auto-group under `"shop"`, or scope any keys with `p2e_ui_set_group`), unlink bars with `p2e_ui_unbind_bar`, and reset remembered focus with `p2e_ui_clear_focus`.
- **Scene transitions and Global HUDs:** transient bindings, bars, and focus memory clear automatically on scene transitions so stale entities cannot leak across scenes; Global HUD scripts repopulate them from persistent variables in `start`.
- **Large RPG tip:** reuse shared `detail.*` keys for the active selection rather than allocating per-entry detail bindings, and pre-hash hot keys with `p2e_hash` and `*_id` setters.

## Localisation

**There is no localisation system.** The engine has no string tables or language switch. Text is stored as authored, and a
translated game would have to keep its own scene or game-data variants and choose between them with scripts. Left-to-right text
only, no shaping.

## Verification

Written from the Getting Started text and fonts section and the gameplay guide. Not rerun in the editor.

## Next

[Menu and HUD walkthrough](menu-hud.html), [dialogue](dialogue-quests-inventory.html).
