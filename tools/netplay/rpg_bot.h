/* A scripted traveller for The Quiet Bell played by two. It is given only what a
 * client is shown (p2e/netparty.h) and answers with held buttons, so the desktop
 * client, the loopback test and the console check all play with it. It knows the
 * role-playing template's places and the script's variables
 * (samples/rpg/scripts/rpg.c). No allocation and no files. */
#ifndef P2E_NETPLAY_RPG_BOT_H
#define P2E_NETPLAY_RPG_BOT_H

#include <math.h>
#include <string.h>

#include "p2e/game.h"
#include "p2e/net.h"

enum {
    RPG_V_RULES, RPG_V_HP, RPG_V_ATTACK, RPG_V_DEFENSE, RPG_V_MODE, RPG_V_CHESTS, RPG_V_BEATEN,
    RPG_V_PLACE = 9, RPG_V_FALLS = 10, RPG_V_FOE = 11, RPG_V_CHOICE = 13, RPG_V_HP2 = 29
};
enum { RPG_REAL = 1, RPG_TURNS = 2 };
enum { RPG_TITLE = 1, RPG_TOWN, RPG_VAULT, RPG_ENDING };
enum { RPG_WALK, RPG_TALK, RPG_BAG, RPG_COMMAND, RPG_REPLY, RPG_BATTLE_BAG, RPG_FALLEN };

typedef struct RpgBot {
    uint32_t ticks, hold, wait, still, detour;
    uint32_t ended; /* ticks the ending has been on show */
    float last[2];
    uint16_t buttons; /* of the action under way */
    uint8_t rules;    /* what to pick on the title screen */
    uint8_t idle;     /* nonzero: hold nothing, to leave the other alone */
} RpgBot;

static inline void rpg_bot_init(RpgBot *b, int rules)
{
    memset(b, 0, sizeof *b);
    b->rules = (uint8_t)rules;
}

/* Hold `buttons` for `hold` ticks, then nothing for `wait`. */
static inline void rpg_do(RpgBot *b, uint32_t buttons, uint32_t hold, uint32_t wait)
{
    b->buttons = (uint16_t)buttons;
    b->hold = hold;
    b->wait = wait;
}

/* The runtime's calls take a world they could change; this changes nothing. */
static inline uint32_t rpg_tagged(const P2eWorld *w, const char *tag, uint32_t index)
{
    const uint32_t hash = p2e_hash(tag);
    uint32_t e = P2E_NONE;
    while ((e = p2e_find(w, hash, e)) != P2E_NONE)
        if (p2e_enabled(w, e) && !index--) return e;
    return P2E_NONE;
}

static inline uint32_t rpg_body(const P2eWorld *w, unsigned slot)
{
    return slot ? p2e_find(w, p2e_hash("partner"), P2E_NONE) : p2e_player(w);
}

static inline int rpg_there(const P2eWorld *w, unsigned slot)
{
    const uint32_t body = rpg_body(w, slot);
    return body != P2E_NONE && p2e_enabled(w, body);
}

static inline int rpg_health(const P2eWorld *w, unsigned slot)
{
    return (int)p2e_var(w, slot ? RPG_V_HP2 : RPG_V_HP);
}

/* Move the focus of the menu `tag` to its `index`th row, then pick it. */
static inline void rpg_choose(RpgBot *b, const P2eWorld *w, const char *tag, uint32_t index)
{
    const uint32_t wanted = rpg_tagged(w, tag, index);
    if (wanted == P2E_NONE) return;
    rpg_do(b, p2e_focused(w) == wanted ? P2E_PAD_CROSS : P2E_PAD_DOWN, 4, 30);
}

/* The row of the bag that lists `name`, or P2E_NONE. Rows 0 to 7 are the
 * items in the order held; CLOSE is the last shown. */
static inline uint32_t rpg_row(const P2eWorld *w, const char *name)
{
    uint32_t row, held;
    for (row = 0; row < 8 && p2e_item_held(w, row, &held); ++row)
        if (held == p2e_hash(name)) return row;
    return P2E_NONE;
}

/* What should be put on, or NULL: the better arms and mail once found. */
static inline const char *rpg_to_wear(const P2eWorld *w)
{
    uint32_t worn = 0;
    if (p2e_item_count(w, p2e_hash("tide_spear")) &&
        !(p2e_equipped(w, P2E_SLOT_WEAPON, &worn) && worn == p2e_hash("tide_spear")))
        return "tide_spear";
    if (!p2e_equipped(w, P2E_SLOT_ARMOR, &worn)) worn = 0;
    if (p2e_item_count(w, p2e_hash("shell_mail")))
        return worn == p2e_hash("shell_mail") ? NULL : "shell_mail";
    if (p2e_item_count(w, p2e_hash("padded_coat")) && !worn) return "padded_coat";
    return NULL;
}

/* Walk to a point: flat out from afar, and in short steps close by, since what
 * is seen is some ticks old. Returns 1 once within `near`. */
static inline int rpg_walk(RpgBot *b, const P2eWorld *w, const float *at, float x, float y, float reach)
{
    const float dx = x - at[0], dy = y - at[1];
    const float ax = fabsf(dx), ay = fabsf(dy), most = ax > ay ? ax : ay;
    uint32_t buttons = 0;
    (void)w;
    if (ax <= reach && ay <= reach) return 1;
    if (ax > reach) buttons |= dx > 0 ? P2E_PAD_RIGHT : P2E_PAD_LEFT;
    if (ay > reach) buttons |= dy > 0 ? P2E_PAD_DOWN : P2E_PAD_UP;
    if (most > 100.0f) {
        rpg_do(b, buttons, 1, 0);
    } else {
        const uint32_t ticks = (uint32_t)(most / 3.0f);
        rpg_do(b, buttons, ticks < 1 ? 1u : ticks > 4 ? 4u : ticks, 28);
    }
    return 0;
}

/* The same by the template's open lanes, round the houses and walls. */
static inline int rpg_go(RpgBot *b, const P2eWorld *w, const float *at, float x, float y, float reach)
{
    const int vault = p2e_var(w, RPG_V_PLACE) == RPG_VAULT;
    const float lane = vault ? 352.0f : 240.0f;
    if (vault && (at[1] < 204.0f) != (y < 204.0f)) { /* through the gap in the middle */
        if (fabsf(at[0] - 400.0f) > 40.0f) rpg_walk(b, w, at, 400.0f, at[1] < 204.0f ? at[1] : lane, 12.0f);
        else rpg_walk(b, w, at, 400.0f, y < 204.0f ? y : lane, 12.0f);
        return 0;
    }
    if (fabsf(at[0] - x) > 48.0f && !(vault && at[1] < 204.0f)) {
        if (fabsf(at[1] - lane) > 20.0f) rpg_walk(b, w, at, at[0], lane, 12.0f);
        else rpg_walk(b, w, at, x, lane, 12.0f);
        return 0;
    }
    return rpg_walk(b, w, at, x, y, reach);
}

/* Walk to a spot and press CROSS there. */
static inline void rpg_use(RpgBot *b, const P2eWorld *w, const float *at, float x, float y)
{
    if (rpg_go(b, w, at, x, y, 8.0f)) rpg_do(b, P2E_PAD_CROSS, 4, 40);
}

static inline void rpg_think(RpgBot *b, P2eWorld *w)
{
    const unsigned me = p2e_view_slot(w) & 1u, other = me ^ 1u;
    const int place = (int)p2e_var(w, RPG_V_PLACE), mode = (int)p2e_var(w, RPG_V_MODE);
    const int lead = ((unsigned)p2e_var(w, P2E_PARTY_LEAD_VAR) & 1u) == me;
    const uint32_t quest = p2e_quest_stage(w, p2e_hash("quiet_bell"));
    const uint32_t body = rpg_body(w, me);
    const float *at;
    int helper; /* the one who does what needs only one */

    if (!(p2e_var(w, P2E_PARTY_VAR) & 4)) return;
    if (rpg_tagged(w, "title", 0) != P2E_NONE) {
        if (lead) rpg_choose(b, w, "title", 0);
        return;
    }
    if (rpg_tagged(w, "rules", 0) != P2E_NONE) {
        if (lead) rpg_choose(b, w, "rules", b->rules == RPG_TURNS ? 1u : 0u);
        return;
    }
    if (place == RPG_ENDING || place == RPG_TITLE || body == P2E_NONE || !p2e_enabled(w, body)) return;
    if (rpg_health(w, me) <= 0 || mode == RPG_FALLEN) return;
    at = p2e_position(w, body);

    if (mode == RPG_TALK) {
        if (!lead) return;
        if (p2e_dialogue_choices(w)) rpg_choose(b, w, "choice", 0);
        else rpg_do(b, P2E_PAD_CROSS, 4, 30);
        return;
    }
    if (mode == RPG_BAG || mode == RPG_BATTLE_BAG) {
        const char *wear = rpg_to_wear(w);
        if (!lead) return;
        if (mode == RPG_BATTLE_BAG) {
            const uint32_t row = rpg_health(w, me) < 14 ? rpg_row(w, "tonic") : P2E_NONE;
            if (row != P2E_NONE) rpg_choose(b, w, "row", row);
            else rpg_do(b, P2E_PAD_CIRCLE, 4, 30);
        } else if (wear && rpg_row(w, wear) != P2E_NONE) {
            rpg_choose(b, w, "row", rpg_row(w, wear));
        } else {
            rpg_do(b, P2E_PAD_CIRCLE, 4, 30);
        }
        return;
    }
    if (mode == RPG_COMMAND) {
        if (lead)
            rpg_choose(b, w, "command", rpg_health(w, me) < 14 && p2e_item_count(w, p2e_hash("tonic")) ? 1u : 0u);
        return;
    }
    if (mode != RPG_WALK) return;

    /* A partner down comes first. */
    if (rpg_there(w, other) && rpg_health(w, other) <= 0) {
        const float *down = p2e_position(w, rpg_body(w, other));
        if (rpg_go(b, w, at, down[0], down[1], 14.0f)) rpg_do(b, P2E_PAD_CROSS, 4, 40);
        return;
    }
    helper = !rpg_there(w, other) || me == 0;
    if (helper && rpg_to_wear(w)) {
        rpg_do(b, P2E_PAD_TRIANGLE, 4, 40);
        return;
    }

    if (place == RPG_TOWN) {
        const int alone = !rpg_there(w, other);
        if (quest == 0) { /* the first asks Anwe */
            if (me == 0 || alone) rpg_use(b, w, at, 208.0f, 236.0f);
        } else if (quest == 1 && !p2e_var(w, RPG_V_CHOICE)) { /* the second sees Tobin */
            if (me == 1 || alone) rpg_use(b, w, at, 592.0f, 236.0f);
        } else if (quest == 4) {
            if (me == 0 || alone) rpg_use(b, w, at, 208.0f, 236.0f);
        } else if (quest != 255 && !(p2e_var(w, RPG_V_CHESTS) & 1)) {
            if (me == 1 || alone) rpg_use(b, w, at, 144.0f, 308.0f);
        } else if (quest != 255) {
            rpg_go(b, w, at, 400.0f, 40.0f, 6.0f);
        }
        return;
    }
    if (place == RPG_VAULT) {
        /* Bits of V_BEATEN, west first, and the chest before the king. */
        static const int order[4] = {0, 2, 1, 3};
        static const float home[5][2] = {{144, 240}, {624, 240}, {144, 368}, {624, 368}, {400, 80}};
        const int beaten = (int)p2e_var(w, RPG_V_BEATEN);
        int i, bit = -1;
        uint32_t foe = P2E_NONE, e;
        float x, y, d, best = 1e9f;
        for (i = 0; i < 4 && bit < 0; ++i)
            if (!(beaten & (1 << order[i]))) bit = order[i];
        if (bit < 0 && !(p2e_var(w, RPG_V_CHESTS) & 2)) {
            if (helper) rpg_use(b, w, at, 688.0f, 336.0f);
            return;
        }
        if (bit < 0 && !(beaten & 16)) bit = 4;
        if (bit < 0) {
            rpg_go(b, w, at, 400.0f, 486.0f, 6.0f);
            return;
        }
        x = home[bit][0];
        y = home[bit][1];
        /* The foe nearest to where the wanted one lives. */
        for (i = 0; (e = rpg_tagged(w, "foe", (uint32_t)i)) != P2E_NONE; ++i) {
            const float *p = p2e_position(w, e);
            d = (p[0] - x) * (p[0] - x) + (p[1] - y) * (p[1] - y);
            if (d < best && d < 120.0f * 120.0f) {
                best = d;
                foe = e;
            }
        }
        if (foe != P2E_NONE) {
            x = p2e_position(w, foe)[0];
            y = p2e_position(w, foe)[1];
        }
        d = (x - at[0]) * (x - at[0]) + (y - at[1]) * (y - at[1]);
        if (d < 40.0f * 40.0f) {
            if (p2e_var(w, RPG_V_RULES) == RPG_REAL) rpg_do(b, P2E_PAD_CROSS, 4, 18);
            return; /* by turns, the foe starts the fight itself */
        }
        rpg_go(b, w, at, x, y, 24.0f);
    }
}

/* One tick of held input from what the client's world shows. */
static inline P2eNetInputSample rpg_bot(RpgBot *b, P2eWorld *w)
{
    P2eNetInputSample held;
    memset(&held, 0, sizeof held);
    ++b->ticks;
    if (p2e_var(w, RPG_V_PLACE) == RPG_ENDING) ++b->ended;
    if (b->idle) {
        b->hold = b->wait = 0;
        return held;
    }
    if (!b->hold && !b->wait) rpg_think(b, w);
    if (b->hold) {
        --b->hold;
        held.buttons = b->buttons;
    } else if (b->wait) {
        --b->wait;
    }
    /* Caught on a corner while walking: step aside for a moment. */
    if ((held.buttons & (P2E_PAD_UP | P2E_PAD_DOWN | P2E_PAD_LEFT | P2E_PAD_RIGHT)) &&
        p2e_var(w, RPG_V_MODE) == RPG_WALK) {
        const uint32_t body = rpg_body(w, p2e_view_slot(w) & 1u);
        if (body != P2E_NONE) {
            const float *at = p2e_position(w, body);
            if (fabsf(at[0] - b->last[0]) + fabsf(at[1] - b->last[1]) < 0.5f) ++b->still;
            else b->still = 0;
            b->last[0] = at[0];
            b->last[1] = at[1];
            if (b->still > 90) {
                b->still = 0;
                b->detour = 20;
            }
        }
    }
    if (b->detour) {
        --b->detour;
        held.buttons = (b->ticks / 600u) & 1u ? P2E_PAD_LEFT : P2E_PAD_RIGHT;
    }
    return held;
}

#endif
