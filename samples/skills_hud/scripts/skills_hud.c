/* 14-skill RPG Global HUD example for Mercury Engine.
 *
 * Persistent storage used: ONLY v0..v13 (one int32 XP total per skill).
 * Transient UI state (menu open/closed, selected skill, cached levels, total
 * level, XP-to-next, progress percentage, progress bar fill) stays in script
 * state and runtime UI bindings (`p2e_ui_*`) — zero persistent variables spent
 * on presentation.
 *
 * Controls (DualShock 2 / Desktop Play):
 *   Select / Backspace : open or close the Skills Menu
 *   D-pad  / Arrows    : navigate 14 skills (2 columns) while menu is open
 *   Cross  / Space, Z  : train the focused skill (+125 XP) while menu is open
 *   Circle / X         : close the Skills Menu and resume 3D exploration
 *   Start  / Enter     : request a save in slot 0
 */
#include "p2e/game.h"

#define SKILL_COUNT 14u
#define MAX_LEVEL 99u

static const char *const kSkillNames[SKILL_COUNT] = {
    "ATTACK",      "HITPOINTS", "MINING",    "STRENGTH", "AGILITY",
    "DEFENCE",     "FISHING",   "ARCHERY",   "COOKING",  "PRAYER",
    "CRAFTING",    "PYROMANCY", "MAGIC",     "WOODCUTTING"
};

/* Precomputed integer XP thresholds for levels 1..99 (RuneScape-style curve,
 * bounded deterministic integer math, no heap or runtime pow()). */
static int32_t xp_for_level(uint32_t level)
{
    uint32_t i;
    int32_t points = 0;
    if (level <= 1u) return 0;
    if (level > MAX_LEVEL) level = MAX_LEVEL;
    for (i = 1u; i < level; i++) {
        /* Smooth exponential growth: base 75 * (1.105^(i-1)) approx via integer step */
        int32_t step = (int32_t)(i * 80u + (i * i * 14u));
        points += step;
    }
    return points;
}

static uint32_t level_from_xp(int32_t xp)
{
    uint32_t lvl = 1u;
    if (xp <= 0) return 1u;
    while (lvl < MAX_LEVEL && xp >= xp_for_level(lvl + 1u)) lvl++;
    return lvl;
}

static const char *const kLevelKeys[SKILL_COUNT] = {
    "sk0.lvl",  "sk1.lvl",  "sk2.lvl",  "sk3.lvl",  "sk4.lvl",
    "sk5.lvl",  "sk6.lvl",  "sk7.lvl",  "sk8.lvl",  "sk9.lvl",
    "sk10.lvl", "sk11.lvl", "sk12.lvl", "sk13.lvl"
};

static const uint8_t kFocusHighlight[4] = {255, 220, 72, 255};

/* self->state.i[0]: 1 if Skills Menu is open, 0 if closed
 * self->state.i[1]: currently selected skill index (0..13)
 * self->state.i[2]: cached entity index of first skill item (for quick index lookup) */

static void sync_all_skills(P2eWorld *w)
{
    uint32_t i;
    int32_t total_level = 0;
    for (i = 0; i < SKILL_COUNT; i++) {
        const int32_t xp = p2e_var(w, i);
        const uint32_t lvl = level_from_xp(xp);
        total_level += (int32_t)lvl;
        p2e_ui_set_int(w, kLevelKeys[i], (int32_t)lvl);
    }
    p2e_ui_set_int(w, "total.lvl", total_level);
    /* Compact Mining HUD counter without consuming v19..v20. */
    p2e_ui_set_int(w, "m.lvl", (int32_t)level_from_xp(p2e_var(w, 2u)));
    p2e_ui_set_int(w, "m.xp", p2e_var(w, 2u));
}

static void sync_details(P2eWorld *w, uint32_t skill)
{
    int32_t xp, cur_floor, next_floor, remaining;
    uint32_t lvl;
    float progress = 1.0f;
    if (skill >= SKILL_COUNT) skill = 0u;
    xp = p2e_var(w, skill);
    if (xp < 0) xp = 0;
    lvl = level_from_xp(xp);
    cur_floor = xp_for_level(lvl);
    if (lvl < MAX_LEVEL) {
        next_floor = xp_for_level(lvl + 1u);
        remaining = next_floor - xp;
        if (remaining < 0) remaining = 0;
        if (next_floor > cur_floor)
            progress = (float)(xp - cur_floor) / (float)(next_floor - cur_floor);
    } else {
        remaining = 0;
        progress = 1.0f;
    }
    p2e_ui_set_text(w, "detail.name", kSkillNames[skill]);
    p2e_ui_set_int(w, "detail.lvl", (int32_t)lvl);
    p2e_ui_set_int(w, "detail.xp", xp);
    p2e_ui_set_int(w, "detail.next", remaining);
    p2e_ui_set_progress(w, "detail.pct", progress);
}

static uint32_t skill_index_for_entity(const P2eWorld *w, uint32_t entity)
{
    const uint32_t tag = p2e_hash("skill_item");
    uint32_t it = P2E_NONE;
    uint32_t idx = 0u;
    while ((it = p2e_find(w, tag, it)) != P2E_NONE) {
        if (it == entity) return idx < SKILL_COUNT ? idx : 0u;
        idx++;
    }
    return 0u;
}

static void set_menu_open(P2eWorld *w, P2eScript *self, int open)
{
    self->state.i[0] = open ? 1 : 0;
    p2e_ui_set_panel_visible(w, "skills_menu", open);
    p2e_set_player_control(w, !open);
    p2e_ui_set_text(w, "hud.hint", open ? "DPAD:NAV  X:TRAIN  O:CLOSE" : "SELECT:SKILLS  START:SAVE");
    if (open) {
        sync_all_skills(w);
        sync_details(w, (uint32_t)self->state.i[1]);
    } else {
        p2e_set_focus(w, P2E_NONE);
    }
}

static void skills_hud_start(P2eWorld *w, P2eScript *self)
{
    uint32_t bar;
    /* Seed starter XP once if fresh game (all 14 XP vars zero). */
    if (p2e_var(w, 1u) == 0 && p2e_var(w, 2u) == 0 && p2e_var(w, 12u) == 0) {
        p2e_set_var(w, 1u, xp_for_level(10u)); /* Hitpoints lvl 10 */
        p2e_set_var(w, 2u, 240);               /* Mining partial progress */
        p2e_set_var(w, 12u, 520);              /* Magic */
    }
    bar = p2e_find(w, p2e_hash("detail_bar"), P2E_NONE);
    if (bar != P2E_NONE) p2e_ui_bind_bar(w, bar, "detail.pct");
    self->state.i[0] = 0;
    self->state.i[1] = 2; /* start focused on Mining when opened or top-left */
    sync_all_skills(w);
    sync_details(w, 0u);
    set_menu_open(w, self, 0);
}

static void skills_hud_update(P2eWorld *w, P2eScript *self, float dt)
{
    const uint32_t pressed = p2e_pressed(w);
    const int open = self->state.i[0] != 0;
    (void)dt;

    if (pressed & P2E_PAD_SELECT) {
        set_menu_open(w, self, !open);
        return;
    }
    if (!open) {
        if (pressed & P2E_PAD_START) p2e_request_save(w, 0u);
        return;
    }
    if (pressed & P2E_PAD_CIRCLE) {
        set_menu_open(w, self, 0);
        return;
    }
    {
        const uint32_t activated = p2e_ui_menu_update(w, p2e_hash("skill_item"), kFocusHighlight);
        const uint32_t focused = p2e_focused(w);
        if (focused != P2E_NONE) {
            const uint32_t idx = skill_index_for_entity(w, focused);
            self->state.i[1] = (int32_t)idx;
            if (activated != P2E_NONE) {
                p2e_set_var(w, idx, p2e_var(w, idx) + 125);
                sync_all_skills(w);
            }
            sync_details(w, idx);
        }
    }
}

P2E_REGISTER({.name = "skills_hud", .start = skills_hud_start, .update = skills_hud_update});
