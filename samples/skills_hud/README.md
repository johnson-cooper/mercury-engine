# Skills HUD Sample (14-Skill RPG Global HUD)

Demonstrates Mercury Engine's runtime UI binding system (`p2e_ui_*`), non-destructive panel
visibility (`p2e_ui_set_panel_visible`), player input suppression (`p2e_set_player_control`),
and per-tag focus restoration (`p2e_ui_menu_update`) across two 3D first-person scenes sharing
a single Global HUD (`scenes/hud.p2scene`).

## Persistent Variable Budget

Only **14 persistent variables (`v0`–`v13`)** are used (one `int32_t` XP total per skill).
Zero persistent variables are consumed by:

- Menu open/closed state (kept in `self->state.i[0]`)
- Selected skill index (kept in `self->state.i[1]` and `p2e_ui_menu_update` focus memory)
- Cached per-skill levels (`{ui:sk0.lvl}`..`{ui:sk13.lvl}`)
- Total level (`{ui:total.lvl}`) and compact Mining HUD (`{ui:mine.lvl}`, `{ui:mine.xp}`)
- Reusable selected-skill details panel (`{ui:detail.name}`, `{ui:detail.lvl}`, `{ui:detail.xp}`,
  `{ui:detail.next}`, `{ui:detail.pct}`, plus left-anchored progress bar `detail_bar`)

## Controls

| Action | DualShock 2 | Desktop Play |
|---|---|---|
| Open / close Skills Menu | `Select` | `Backspace` |
| Navigate 14 skills (2 columns) | `D-pad` | `Arrows` or `WASD` |
| Train selected skill (+125 XP) | `Cross` | `Space` or `Z` |
| Close Skills Menu | `Circle` | `X` |
| Save slot 0 (while exploring) | `Start` | `Enter` |

Walk through the glowing doorway at the north end of `scenes/dungeon.p2scene` to transition
to `scenes/crypt.p2scene`: the Global HUD stays active and `v0`–`v13` persist across scenes.
