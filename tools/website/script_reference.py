"""Render the native behaviour API from the C headers at site build time."""

import re


HEADERS = ("game.h", "query.h", "format.h", "runtime.h")
NOTES = {
    "p2e_input": "Returns the current input of the primary actor.",
    "p2e_actor_input": "Returns the current input for a seat, or neutral input for an invalid seat.",
    "p2e_actor_pressed": "Returns new button presses for a seat, or zero for an invalid seat.",
    "p2e_actor_place": "Places a first-person actor at the given eye and yaw. Returns zero if unavailable.",
    "p2e_set_camera": "Selects the camera used by a view. An invalid or disabled camera falls back to the first enabled one.",
    "P2E_EVENT_ACTIVATE": "Menu activation. Target is the selected item and value is zero.",
    "p2e_focused": "Returns the focused menu entity.",
    "p2e_entity_count": "Returns the number of dense entity slots in this scene, including disabled entities.",
    "p2e_rotate": "Rotates the entity about the specified axis by radians.",
    "p2e_enabled": "Tests whether the entity is enabled.",
    "p2e_has_tag": "Tests whether the entity has the given tag hash.",
    "p2e_despawn": "Disables the entity and invokes its destroy callback if present.",
    "p2e_overlap": "Tests whether two entities with triggers overlap.",
    "p2e_health_max": "Reads the entity's maximum health.",
    "p2e_path_status": "Reads the status of the owner's path request.",
    "p2e_path_waypoint": "Writes the indexed waypoint when one exists.",
    "p2e_path_cancel": "Releases the owner's path request.",
    "p2e_send": "Queues an event with the target, name hash and signed value.",
    "p2e_cancel_timer": "Cancels the timer with the matching owner and name hash.",
    "p2e_var": "Reads one of the 256 signed game variables.",
    "p2e_set_var": "Sets one of the 256 signed game variables.",
    "p2e_item_count": "Reads the quantity held for an item name hash.",
    "p2e_item_give": "Adds up to the requested count and returns the quantity added.",
    "p2e_item_take": "Removes up to the requested count and returns the quantity removed.",
    "p2e_equip": "Equips a held item by its name hash.",
    "p2e_equipped": "Looks up the item name hash in an equipment slot.",
    "p2e_set_quest_stage": "Sets the stage for the quest named by hash.",
    "p2e_dialogue_start": "Opens the named dialogue owned by the given entity.",
    "p2e_dialogue_open": "Tests whether dialogue is active.",
    "p2e_dialogue_choices": "Reads the number of choices on the current line.",
    "p2e_dialogue_choose": "Selects a choice by index.",
    "p2e_dialogue_advance": "Advances the current conversation.",
    "p2e_dialogue_close": "Closes the current conversation.",
    "P2E_EVENT_NOT_LOADED": "Reports an unsuccessful load to scripts in the current world.",
    "p2e_request_save": "Queues a save in the specified slot.",
    "p2e_request_load": "Queues a load from the specified slot.",
    "p2e_save_status": "Reads the most recent save or load status.",
    "p2e_loop_stop": "Stops a loop using its handle.",
    "p2e_set_effects_volume": "Sets effects volume.",
    "p2e_set_music_volume": "Sets music volume.",
    "p2e_stop": "Stops the entity's keyframe animation at its current position.",
    "p2e_playing": "Tests whether the entity's keyframe animation is playing.",
    "P2E_EVENT_SECTOR_RELEASED": "A sector has been released.",
    "p2e_sector_state": "Reads the streaming state of a sector entity.",
    "p2e_race_checkpoints": "Returns the number of checkpoints on the track.",
    "p2e_query_segment": "Checks the selected collision geometry along the finite start-to-end segment.",
}


SUPPLEMENT = {
    "format.h": {"p2e_hash"},
    "runtime.h": {
        "p2e_look_rotation", "p2e_text_ink_bounds", "p2e_world_raycast",
        "p2e_world_collide_sphere",
    },
}

COMMENT = r"/\*.*?\*/"
FUNCTION = (
    r"^(?P<signature>(?:static inline )?[A-Za-z_]\w*(?:[ \t]+[A-Za-z_]\w*)*"
    r"[ \t]+\**(?P<name>p2e_\w+)\([^;{}]*?\))\s*(?:;|(?=\{))"
)
TOKEN = re.compile(
    rf"(?P<comment>{COMMENT})|{FUNCTION}|"
    r'^(?P<event>#define P2E_EVENT_\w+ p2e_hash\("[^"]+"\))',
    re.MULTILINE | re.DOTALL,
)


def api_entries(root):
    """Yield (section, identifier, signature, header documentation)."""
    for filename in HEADERS:
        source = (root / "runtime/common/include/p2e" / filename).read_text(encoding="utf-8")
        section = {
            "game.h": "Behaviour registration",
            "query.h": "3D collision queries",
            "format.h": "Names and hashes",
            "runtime.h": "Math, text and geometry",
        }[filename]
        matches = list(TOKEN.finditer(source))
        previous = None
        for index, match in enumerate(matches):
            comment = match["comment"]
            if comment:
                banner = re.match(r"/\* --- (.+?) -+ \*/", comment)
                if banner:
                    section = banner[1].rstrip(". ")
                previous = None if banner else match
                continue
            signature = match["signature"] or match["event"]
            name = match["name"] or signature.split()[1]
            if filename in SUPPLEMENT and name not in SUPPLEMENT[filename]:
                previous = None
                continue
            notes = []
            if previous and not source[previous.end():match.start()].strip():
                if "\n" in source[previous.end():match.start()]:
                    before_comment = source[:previous.start()].rsplit("\n", 1)[-1]
                    if not before_comment.strip():
                        notes.append(previous["comment"])
            if index + 1 < len(matches):
                following = matches[index + 1]
                gap = source[match.end():following.start()]
                if following["comment"] and "\n" not in gap and not gap.strip():
                    notes.append(following["comment"])
            cleaned = " ".join(
                " ".join(line.strip().lstrip("*").strip() for line in note[2:-2].splitlines())
                for note in notes
            ).strip()
            yield section, name, " ".join(signature.split()), cleaned or NOTES.get(name, "")
            previous = None


def render(root):
    lines = []
    section = None
    for group, name, signature, notes in api_entries(root):
        if group != section:
            lines.extend([f"## {group}", ""])
            section = group
        lines.extend([f"### `{name}`", "", "```c", signature, "```", ""])
        if notes:
            lines.extend([notes, ""])
    return "\n".join(lines)
