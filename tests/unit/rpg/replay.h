/* Plays The Quiet Bell from the pad, once under each rule set, for the host test
 * and the PS2 build alike. It reads public state to steer and gives nothing but
 * buttons, so both finish the game the way a player would: talk, fall to the
 * Mire King, choose Tobin's gift, fight, loot, equip, save, quit, continue,
 * beat the king and ring the bell. */
#ifndef RPG_REPLAY_H
#define RPG_REPLAY_H
#include <stdio.h>
#include <string.h>
#include "p2e/game.h"
#include "p2e/save.h"

/* The template's variables, places and modes (samples/rpg/scripts/rpg.c). */
enum { RV_RULES, RV_HP, RV_ATTACK, RV_DEFENSE, RV_MODE, RV_CHESTS, RV_BEATEN, RV_PLACE = 9, RV_FALLS, RV_CHOICE = 13 };
enum { RP_TITLE = 1, RP_TOWN, RP_VAULT, RP_ENDING };
enum { RM_WALK, RM_TALK, RM_BAG, RM_COMMAND, RM_REPLY, RM_BATTLE_BAG, RM_FALLEN };
/* Foes, in entity order. */
enum { CRAB_WEST, CRAB_EAST, MOTH_WEST, MOTH_EAST, MIRE_KING };

typedef enum RpgOp {
    R_PLACE, /* wait until settled in place a */
    R_PICK,  /* choose the a-th entity tagged `tag` in a menu */
    R_GO,    /* walk to a, b, or through a door on the way */
    R_KEY,   /* press button a until the mode is b */
    R_TALK,  /* talk to whoever is here, taking choice a */
    R_NEAR,  /* walk up to foe a until it fights */
    R_KILL,  /* fight foe a until it is gone */
    R_FALL,  /* fight foe a without healing, and wake in the village */
    R_FLEE,  /* turns: meet foe a and run */
    R_CHEST, /* open the chest here, which is bit a */
    R_ROW,   /* in the bag, choose the item `tag` */
    R_SAVE,  /* in the bag, save and wait for it */
    R_DWELL, /* give nothing for a steps; `tag` names a moment worth a picture */
    R_MARK,  /* remember the game */
    R_CHECK, /* the game is as remembered */
    R_DONE
} RpgOp;

typedef struct RpgStep {
    uint8_t op, only; /* only: 0 both rule sets, 1 real time, 2 turns */
    int16_t a, b;
    const char *tag;
} RpgStep;

static const RpgStep kRpgSteps[] = {
    {R_PLACE, 0, RP_TITLE, 0, 0},
    {R_DWELL, 1, 240, 0, "title"},
    {R_PICK, 0, 0, 0, "title"}, /* New Game */
    {R_PICK, 1, 0, 0, "rules"},
    {R_PICK, 2, 1, 0, "rules"},
    {R_PLACE, 0, RP_TOWN, 0, 0},
    {R_DWELL, 1, 240, 0, "village"},
    {R_GO, 0, 208, 236, 0}, /* Anwe */
    {R_KEY, 0, P2E_PAD_CROSS, RM_TALK, 0},
    {R_KEY, 1, P2E_PAD_CROSS, RM_TALK, 0},
    {R_DWELL, 1, 240, 0, "talk"},
    {R_TALK, 0, 0, 0, 0},
    {R_GO, 0, 400, 236, 0},
    {R_GO, 0, 400, 40, 0},
    {R_PLACE, 0, RP_VAULT, 0, 0},
    {R_FALL, 0, MIRE_KING, 0, 0},
    {R_GO, 0, 592, 236, 0}, /* Tobin: the coat, or the tonics */
    {R_TALK, 1, 0, 0, 0},
    {R_TALK, 2, 1, 0, 0},
    {R_GO, 0, 144, 308, 0},
    {R_CHEST, 0, 0, 0, 0},
    {R_GO, 0, 400, 236, 0},
    {R_GO, 0, 400, 40, 0},
    {R_PLACE, 0, RP_VAULT, 0, 0},
    {R_FLEE, 2, CRAB_WEST, 0, 0},
    {R_NEAR, 0, CRAB_WEST, 0, 0},
    {R_DWELL, 1, 90, 0, "combat"},
    {R_DWELL, 2, 240, 0, "battle"},
    {R_KILL, 0, CRAB_WEST, 0, 0}, /* drops the shell mail */
    {R_KEY, 0, P2E_PAD_TRIANGLE, RM_BAG, 0},
    {R_ROW, 0, 0, 0, "shell_mail"},
    {R_SAVE, 0, 0, 0, 0},
    {R_DWELL, 1, 240, 0, "bag"},
    {R_MARK, 0, 0, 0, 0},
    {R_KEY, 0, P2E_PAD_CIRCLE, RM_WALK, 0},
    {R_KILL, 0, MOTH_WEST, 0, 0}, /* something to lose by loading */
    {R_KEY, 0, P2E_PAD_TRIANGLE, RM_BAG, 0},
    {R_PICK, 0, 9, 0, "row"}, /* Quit to title */
    {R_PLACE, 0, RP_TITLE, 0, 0},
    {R_PICK, 0, 1, 0, "title"}, /* Continue */
    {R_PLACE, 0, RP_VAULT, 0, 0},
    {R_CHECK, 0, 0, 0, 0},
    {R_KILL, 0, MOTH_WEST, 0, 0},
    {R_GO, 0, 400, 352, 0},
    {R_KILL, 0, CRAB_EAST, 0, 0},
    {R_KILL, 0, MOTH_EAST, 0, 0},
    {R_GO, 0, 688, 336, 0},
    {R_CHEST, 0, 1, 0, 0},
    {R_KEY, 0, P2E_PAD_TRIANGLE, RM_BAG, 0},
    {R_ROW, 0, 0, 0, "tide_spear"},
    {R_KEY, 0, P2E_PAD_CIRCLE, RM_WALK, 0},
    {R_GO, 0, 400, 240, 0},
    {R_KILL, 0, MIRE_KING, 0, 0},
    {R_GO, 0, 400, 496, 0},
    {R_PLACE, 0, RP_TOWN, 0, 0},
    {R_GO, 0, 208, 236, 0},
    {R_TALK, 0, 0, 0, 0}, /* hang the clapper */
    {R_PLACE, 0, RP_ENDING, 0, 0},
    {R_DWELL, 2, 240, 0, "ending"},
    {R_DONE, 0, 0, 0, 0},
};

#define RPG_STEP_LIMIT 3000u /* for one instruction, after which the run has failed */

typedef struct RpgState {
    int32_t items[6], weapon, armor, stage, hp, chests, beaten, choice, falls;
} RpgState;

typedef struct RpgReplay {
    uint32_t at, rules; /* instruction; 1 real time, 2 turns */
    uint32_t spent, steps, last, input_hash, phase;
    int place; /* where the current instruction began */
    int saved, restored, fled, failed, finished;
    const char *shot; /* set for one step when a picture is worth taking */
    RpgState mark;
    char result[2][256];
} RpgReplay;

static inline void rpg_replay_init(RpgReplay *r)
{
    memset(r, 0, sizeof *r);
    r->rules = 1;
}

static const char *const kRpgItems[6] = {"reed_knife", "tide_spear", "padded_coat", "shell_mail", "tonic", "clapper"};

static inline void rpg_state(const P2eWorld *w, RpgState *s)
{
    uint32_t name, i;
    int slot;
    memset(s, 0, sizeof *s);
    for (i = 0; i < 6; i++) s->items[i] = (int32_t)p2e_item_count(w, p2e_hash(kRpgItems[i]));
    for (slot = 0; slot < 2; slot++) {
        if (!p2e_equipped(w, slot ? P2E_SLOT_ARMOR : P2E_SLOT_WEAPON, &name)) continue;
        for (i = 0; i < 6; i++)
            if (p2e_hash(kRpgItems[i]) == name) *(slot ? &s->armor : &s->weapon) = (int32_t)i + 1;
    }
    s->stage = (int32_t)p2e_quest_stage(w, p2e_hash("quiet_bell"));
    s->hp = p2e_var(w, RV_HP);
    s->chests = p2e_var(w, RV_CHESTS);
    s->beaten = p2e_var(w, RV_BEATEN);
    s->choice = p2e_var(w, RV_CHOICE);
    s->falls = p2e_var(w, RV_FALLS);
}

static inline uint32_t rpg_nth(const P2eWorld *w, const char *tag, int n)
{
    const uint32_t hash = p2e_hash(tag);
    uint32_t e = p2e_find(w, hash, P2E_NONE);
    while (n-- > 0 && e != P2E_NONE) e = p2e_find(w, hash, e);
    return e;
}

/* A new press: released for a step if it was just held. */
static inline uint32_t rpg_tap(const RpgReplay *r, uint32_t button) { return r->last & button ? 0u : button; }

/* The d-pad towards a point; 0 once there. */
static inline uint32_t rpg_steer(P2eWorld *w, float x, float y)
{
    const float *at = p2e_position(w, p2e_player(w));
    uint32_t b = 0;
    if (x - at[0] > 4.5f) b |= P2E_PAD_RIGHT;
    if (x - at[0] < -4.5f) b |= P2E_PAD_LEFT;
    if (y - at[1] > 4.5f) b |= P2E_PAD_DOWN;
    if (y - at[1] < -4.5f) b |= P2E_PAD_UP;
    return b;
}

static inline float rpg_distance2(P2eWorld *w, uint32_t entity)
{
    const float *a = p2e_position(w, p2e_player(w)), *b = p2e_position(w, entity);
    return (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]);
}

/* Moves focus down until it is on the entity, then presses CROSS. */
static inline uint32_t rpg_choose(const P2eWorld *w, const RpgReplay *r, uint32_t entity, int *chosen)
{
    uint32_t b;
    *chosen = 0;
    if (entity == P2E_NONE || !p2e_enabled(w, entity)) return 0;
    if (p2e_focused(w) != entity) return rpg_tap(r, P2E_PAD_DOWN);
    b = rpg_tap(r, P2E_PAD_CROSS);
    *chosen = b != 0;
    return b;
}

static inline int rpg_row(const P2eWorld *w, const char *item)
{
    uint32_t name, i;
    for (i = 0; i < 8; i++)
        if (p2e_item_held(w, i, &name) && name == p2e_hash(item)) return (int)i;
    return -1;
}

static inline void rpg_next(RpgReplay *r)
{
    r->at++;
    r->spent = 0;
    r->phase = 0;
}

static inline uint32_t rpg_buttons(RpgReplay *r, P2eWorld *w)
{
    const RpgStep *s = &kRpgSteps[r->at];
    const int mode = p2e_var(w, RV_MODE), place = p2e_var(w, RV_PLACE);
    const int settled = w->time > 0.21f; /* the scene's scripts have started */
    const int tonic = rpg_row(w, "tonic");
    const int heal = s->op != R_FALL && tonic >= 0 && p2e_var(w, RV_HP) <= 12;
    const int in_field = place == RP_TOWN || place == RP_VAULT;
    int chosen = 0;
    uint32_t b = 0;

    while (s->only && s->only != r->rules) {
        rpg_next(r);
        s = &kRpgSteps[r->at];
    }
    if (!r->spent++) r->place = place;
    if (r->spent > RPG_STEP_LIMIT && s->op != R_DONE) {
        r->failed = (int)r->at + 1;
        return 0;
    }
    if (!settled) return 0;

    /* A fight, and drinking when hurt, go the same way whatever was asked. */
    if (in_field && mode == RM_COMMAND) {
        if (s->op == R_DWELL || s->op == R_NEAR) {
            if (s->op == R_NEAR) rpg_next(r);
            else if (r->spent >= (uint32_t)s->a) rpg_next(r);
            else if (r->spent == 1) r->shot = s->tag;
            return 0;
        }
        b = rpg_choose(w, r, rpg_nth(w, "command", s->op == R_FLEE ? 2 : heal ? 1 : 0), &chosen);
        if (chosen && s->op == R_FLEE) {
            r->fled++;
            r->phase = 1;
        }
        return b;
    }
    if (in_field && (mode == RM_REPLY || mode == RM_FALLEN)) return 0;
    if (in_field && mode == RM_BATTLE_BAG)
        return heal ? rpg_choose(w, r, rpg_nth(w, "row", tonic), &chosen) : rpg_tap(r, P2E_PAD_CIRCLE);
    if (in_field && heal && (s->op == R_KILL || s->op == R_GO)) {
        if (mode == RM_WALK) return rpg_tap(r, P2E_PAD_TRIANGLE);
        if (mode == RM_BAG) return rpg_choose(w, r, rpg_nth(w, "row", tonic), &chosen);
    }
    if (in_field && mode == RM_BAG && (s->op == R_KILL || s->op == R_GO)) return rpg_tap(r, P2E_PAD_CIRCLE);

    switch (s->op) {
    case R_PLACE:
        if (place == s->a && (place == RP_TITLE || place == RP_ENDING || mode == RM_WALK)) rpg_next(r);
        break;
    case R_PICK:
        b = rpg_choose(w, r, rpg_nth(w, s->tag, s->a), &chosen);
        if (chosen) rpg_next(r);
        break;
    case R_GO:
        b = rpg_steer(w, s->a, s->b);
        if (place != r->place || !b) {
            b = 0;
            rpg_next(r);
        }
        break;
    case R_KEY:
        if (mode == s->b) rpg_next(r);
        else b = rpg_tap(r, (uint32_t)s->a);
        break;
    case R_TALK:
        if (place != r->place) { /* the last words ended the scene */
            rpg_next(r);
        } else if (mode == RM_TALK) {
            r->phase = 1;
            if (p2e_dialogue_choices(w)) b = rpg_choose(w, r, rpg_nth(w, "choice", s->a), &chosen);
            else b = rpg_tap(r, P2E_PAD_CROSS);
        } else if (r->phase) {
            rpg_next(r);
        } else {
            b = rpg_tap(r, P2E_PAD_CROSS);
        }
        break;
    case R_NEAR:
    case R_KILL:
    case R_FALL:
    case R_FLEE: {
        const uint32_t foe = rpg_nth(w, "foe", s->a);
        const float *at = p2e_position(w, foe);
        float d2;
        if (s->op == R_FALL) {
            if (r->place == RP_VAULT && place == RP_TOWN && mode == RM_WALK) rpg_next(r);
            if (place != RP_VAULT) break;
        }
        if (s->op == R_FLEE && r->phase) {
            rpg_next(r);
            break;
        }
        if (!at || !p2e_enabled(w, foe)) {
            if (s->op != R_FALL) rpg_next(r);
            break;
        }
        d2 = rpg_distance2(w, foe);
        if (d2 > 30.5f * 30.5f) b = rpg_steer(w, at[0], at[1]);
        if (s->op == R_NEAR) {
            if (d2 < 40.5f * 40.5f && p2e_var(w, RV_RULES) == 1) rpg_next(r);
        } else if (p2e_var(w, RV_RULES) == 1 && d2 < 44.5f * 44.5f) {
            b |= rpg_tap(r, P2E_PAD_CROSS);
        }
        break;
    }
    case R_CHEST:
        if (p2e_var(w, RV_CHESTS) & (1 << s->a)) rpg_next(r);
        else b = rpg_tap(r, P2E_PAD_CROSS);
        break;
    case R_ROW: {
        const int row = rpg_row(w, s->tag);
        if (row < 0) break;
        b = rpg_choose(w, r, rpg_nth(w, "row", row), &chosen);
        if (chosen) rpg_next(r);
        break;
    }
    case R_SAVE:
        if (r->phase) {
            if (p2e_save_status(w) == P2E_SAVE_OK) {
                r->saved++;
                rpg_next(r);
            }
        } else {
            b = rpg_choose(w, r, rpg_nth(w, "row", 8), &chosen);
            if (chosen) r->phase = 1;
        }
        break;
    case R_DWELL:
        if (r->spent == 1) r->shot = s->tag;
        if (r->spent >= (uint32_t)s->a) rpg_next(r);
        break;
    case R_MARK:
        rpg_state(w, &r->mark);
        rpg_next(r);
        break;
    case R_CHECK: {
        RpgState now;
        rpg_state(w, &now);
        r->restored = memcmp(&now, &r->mark, sizeof now) == 0;
        rpg_next(r);
        break;
    }
    default: break;
    }
    return b;
}

static inline void rpg_report(const RpgReplay *r, const P2eWorld *w, char *out, size_t n)
{
    RpgState s;
    rpg_state(w, &s);
    snprintf(out, n,
             "rules=%d stage=%d hp=%d atk=%d def=%d items=%d%d%d%d%d%d weapon=%d armor=%d chests=%x beaten=%x "
             "choice=%d falls=%d saved=%d restored=%d fled=%d steps=%u input=%08x",
             (int)p2e_var(w, RV_RULES), (int)s.stage, (int)s.hp, (int)p2e_var(w, RV_ATTACK), (int)p2e_var(w, RV_DEFENSE),
             (int)s.items[0], (int)s.items[1], (int)s.items[2], (int)s.items[3], (int)s.items[4], (int)s.items[5],
             (int)s.weapon, (int)s.armor, (unsigned)s.chests, (unsigned)s.beaten, (int)s.choice, (int)s.falls, r->saved,
             r->restored, r->fled, (unsigned)r->steps, (unsigned)r->input_hash);
}

/* The pad for this step. After the second ending it gives nothing, with
 * `finished` set; `failed` is the 1-based instruction that never completed. */
static inline P2eInput rpg_input(RpgReplay *r, P2eWorld *w)
{
    P2eInput input = {0, 0.0f, 0.0f, 0.0f, 0.0f};
    r->shot = 0;
    /* Nothing listens while the screen fades out or before the next scene is in, and
     * how many such steps there are depends on float rounding, so none is counted. */
    if (r->finished || r->failed || w->next_scene != P2E_NONE || w->pending_scene != P2E_NONE) return input;
    if (kRpgSteps[r->at].op == R_DONE) {
        if (r->phase == 0) {
            rpg_report(r, w, r->result[r->rules - 1], sizeof r->result[0]);
            if (r->rules == 2) {
                r->finished = 1;
                return input;
            }
            r->phase = 1;
        }
        if (p2e_var(w, RV_PLACE) == RP_TITLE) {
            /* The second run, from New Game. */
            r->rules = 2;
            r->at = r->spent = r->phase = r->steps = r->input_hash = 0;
            r->saved = r->restored = r->fled = 0;
        } else if (w->time > 1.51f) {
            input.buttons = rpg_tap(r, P2E_PAD_CROSS);
        }
    } else {
        input.buttons = rpg_buttons(r, w);
    }
    r->last = input.buttons;
    r->steps++;
    r->input_hash = (r->input_hash ^ input.buttons) * 16777619u;
    return input;
}
#endif
