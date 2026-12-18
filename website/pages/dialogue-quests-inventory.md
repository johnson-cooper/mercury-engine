# Dialogue, quests and inventory

All three live in `data/game.p2data`, edited in **File > Game data...** or by hand (JSON). Scripts name records by `p2e_hash("name")`.

## Records

| Record | Holds | Limit |
|---|---|---|
| Item | `title`, `description`, `max_count` 1..255, `slot`: none, weapon, armor, accessory | 128 |
| Quest | `title`, 1..8 `stages` with journal text | 32 |
| Dialogue | 1..64 `nodes`; starts at the first | 64 (512 nodes total) |
| Node | `speaker`, `text`, up to 2 `effects`, up to 4 `choices`, `next` | |
| Choice | `text`, up to 2 `conditions`, up to 2 `effects`, `next` | |

Every record has an `id` (saves use it) and a unique `name` of at most 31 characters. Keep the ID when you rename. Strings are 127 bytes, 32 KiB in all.
`next` is a node number counting from 0, or `null` to end.

| Kind | Target | Value |
|---|---|---|
| Condition `item_at_least` | item ID | count |
| Conditions `stage_equal`, `stage_at_least` | quest ID | stage |
| Conditions `var_equal`, `var_at_least` | variable 0..63 | number |
| Effects `give`, `take` | item ID | count |
| Effect `set_stage` | quest ID | stage |
| Effects `set_var`, `add_var` | variable 0..63 | number |

Quest stage: 0 not started, 1..n under way, 255 done.

## Walkthrough: a short conversation

1. **File > Game data...**, add a dialogue named `guard`.
2. Node 0: speaker "Guard", text "Halt. Have you a pass?", choices "Yes" (condition `item_at_least` pass 1, next 1) and "No" (next 2).
3. Node 1: "Go in." with next `null`. Node 2: "Then turn back." next `null`.
4. Fix any error shown beside a record; building fails until you do.
5. Add a **Text** entity `{ds}: {dt}` and four more for `{d1}` to `{d4}`, tag the choices `choice`.
6. Start it with `p2e_dialogue_start(w, self->entity, p2e_hash("guard"))` from a trigger. Move focus with `p2e_menu_update`, then
   `p2e_dialogue_choose(w, n)`. The [scripting examples](scripting-examples.html#dialogue) have the full callbacks.

## Calls

Items: `p2e_item_count`, `p2e_item_give`, `p2e_item_take`, `p2e_item_lookup`, `p2e_item_held`. Equipment: `p2e_equip`, `p2e_equipped`.
Quests: `p2e_quest_stage`, `p2e_set_quest_stage`. Dialogue: `p2e_dialogue_start`, `_open`, `_choices`, `_choose`, `_advance`, `_close`;
`P2E_EVENT_DIALOGUE_END` goes to the starting entity.

An unknown name changes nothing. Items, equipment and stages are saved; an open conversation is not.

## Limitation

There is no built-in dialogue box and no localisation. See [UI and fonts](ui-and-fonts.html).

## Verification

From the gameplay guide, `data.h` and the RPG data (items `reed_knife`, `tide_spear`, `padded_coat`, `shell_mail`, `tonic`, `clapper`; one quest; seven dialogues). The
guard conversation is illustrative and was not built. See [The Quiet Bell](rpg.html).

## Next

[Test save and load](save-load.html).
