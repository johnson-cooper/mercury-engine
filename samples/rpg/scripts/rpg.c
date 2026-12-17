/* The Quiet Bell: the behaviours of the rpg template (p2e/game.h).
 *
 * Reedwater's bell has lost its clapper. Anwe asks for it, Tobin offers a coat
 * or tonics, and the Mire King holds it at the bottom of the Sunken Vault. New
 * Game chooses the rules: real time (CROSS strikes, foes close in and hit) or
 * turns (touching a foe opens attack, item, flee). Both use the same items and
 * numbers. Losing returns you to the village with full health.
 *
 * Everything a save needs is in the variables below, the items, the equipment
 * and the quest stage; data/game.p2data holds the items, quest and dialogue.
 * Combat numbers are whole and foes move whole pixels, so the console and the
 * editor play the same game from the same buttons.
 *
 * A server can play it for two (p2e/netparty.h). Each has their own health; the
 * bag, the quest and the level are shared, and so is what is on screen:
 * - Who opens a conversation or the bag leads it. The level waits, as for one.
 * - Turn by turn: who touches the foe acts first; after each of its strikes the
 *   turn passes to the other.
 * - At 0 health a player lies where they fell until the other stands beside
 *   them and presses CROSS, or the party changes place. When neither stands, the
 *   party falls as one player would.
 * - A door takes both. A player who is away has no body; the other leads. */
#include <math.h>
#include "p2e/game.h"
#include "p2e/save.h"

/* The dialogue data sets V_CHOICE, so keep its number. */
enum {
    V_RULES, V_HP, V_ATTACK, V_DEFENSE, V_MODE, V_CHESTS, V_BEATEN, V_FOE_HP, V_FOE_MAX, V_PLACE,
    V_FALLS, V_FOE /* the foe on show: entity + 1 */, V_GRACE, V_CHOICE = 13, V_DEALT, V_TAKEN, V_FOE_KIND
};
enum { RULES_REAL = 1, RULES_TURNS = 2 };
enum { PLACE_TITLE = 1, PLACE_TOWN, PLACE_VAULT, PLACE_ENDING };
/* What the player is doing. Foes move only in MODE_WALK. */
enum { MODE_WALK, MODE_TALK, MODE_BAG, MODE_COMMAND, MODE_REPLY, MODE_BATTLE_BAG, MODE_FALLEN };

#define MAX_HP 30
#define BASE_ATTACK 2
#define BAG_ROWS 8u      /* one for each {n1} to {n8}; later items are not listed */
#define ROW_SAVE 8u      /* after the item rows, in entity order */
#define ROW_CLOSE 10u
#define USE_REACH 40
#define STRIKE_REACH 46
#define STRIKE_STEPS 20  /* between two strikes */
#define TOUCH_REACH 34   /* a foe this close hits, or starts a fight */
#define SIGHT 130        /* a foe this close comes for you */
#define REPLY_STEPS 30   /* before a foe takes its turn */
#define GRACE_STEPS 120  /* after fleeing */
#define V_HP2 29         /* the second player's health; V_HP is the first's */
#define HELP_HP 10       /* of a player helped up */

static const uint8_t kFocus[4] = {255, 196, 72, 255};

/* What the items of data/game.p2data do. One not listed does nothing. */
typedef struct Gear {
    const char *name;
    int attack, defense, heal;
} Gear;
static const Gear kGear[] = {{"reed_knife", 2, 0, 0}, {"tide_spear", 5, 0, 0}, {"padded_coat", 0, 1, 0},
                             {"shell_mail", 0, 3, 0}, {"tonic", 0, 0, 15}};

static const Gear *gear_of(uint32_t name)
{
    uint32_t i;
    for (i = 0; i < sizeof kGear / sizeof kGear[0]; i++)
        if (p2e_hash(kGear[i].name) == name) return &kGear[i];
    return 0;
}

typedef struct Foe {
    uint32_t health;
    int attack, defense;
    int period; /* steps between two hits */
    int pace;   /* steps for one pixel */
} Foe;
static const Foe kFoes[3] = {{14, 7, 1, 70, 2}, {8, 5, 0, 55, 1}, {30, 9, 2, 50, 2}}; /* crab, moth, king */
#define KING 2

static int32_t var(const P2eWorld *w, uint32_t v) { return p2e_var(w, v); }
static void set(P2eWorld *w, uint32_t v, int32_t value) { p2e_set_var(w, v, value); }
static uint32_t quest(const P2eWorld *w) { return p2e_quest_stage(w, p2e_hash("quiet_bell")); }
static void set_quest(P2eWorld *w, uint32_t stage) { p2e_set_quest_stage(w, p2e_hash("quiet_bell"), stage); }

static void set_shown(P2eWorld *w, uint32_t entity, int shown)
{
    if (!shown) p2e_despawn(w, entity);
    else if (!p2e_enabled(w, entity)) p2e_activate(w, entity);
}

static void show(P2eWorld *w, const char *tag, int shown)
{
    const uint32_t hash = p2e_hash(tag);
    uint32_t e = P2E_NONE;
    while ((e = p2e_find(w, hash, e)) != P2E_NONE) set_shown(w, e, shown);
}

/* Shows a message entity from its start; its "note" script hides it again. */
static void say(P2eWorld *w, const char *tag)
{
    const uint32_t e = p2e_find(w, p2e_hash(tag), P2E_NONE);
    if (e != P2E_NONE) p2e_activate(w, e);
}

/* The bag panel covers the middle of the screen: take down what would be drawn
 * across it. The messages the bag itself raises sit clear of its rows. */
static void open_bag(P2eWorld *w, int mode)
{
    static const char *const kCovering[] = {"say-dealt", "say-taken", "say-mail", "say-tonic", "say-tonics",
                                            "say-spear", "say-clapper", "say-full", "say-empty", "say-sealed",
                                            "say-fled", "say-fell", "say-down", "say-up"};
    uint32_t i;
    for (i = 0; i < sizeof kCovering / sizeof kCovering[0]; i++) show(w, kCovering[i], 0);
    set(w, V_MODE, mode);
}

/* Which of the tagged entities this is, counting from 0 in entity order. */
static uint32_t place_in(const P2eWorld *w, const char *tag, uint32_t entity)
{
    const uint32_t hash = p2e_hash(tag);
    uint32_t e = P2E_NONE, at = 0;
    while ((e = p2e_find(w, hash, e)) != P2E_NONE && e != entity) at++;
    return at;
}

static int near_enough(const float *a, const float *b, int reach)
{
    const float x = a[0] - b[0], y = a[1] - b[1];
    return x * x + y * y < (float)(reach * reach) + 0.5f;
}

/* --- Two players ----------------------------------------------------------- */

/* P2E_PARTY_VAR is 0 in single player, where all of this comes to the one
 * player and V_HP. */
static int party(const P2eWorld *w) { return var(w, P2E_PARTY_VAR) != 0; }
static uint32_t players(const P2eWorld *w) { return party(w) ? 2u : 1u; }
static uint32_t body(const P2eWorld *w, uint32_t slot) { return p2e_actor_entity(w, slot); }
static uint32_t health_of(uint32_t slot) { return slot ? V_HP2 : V_HP; }

/* Whether the player is in the level, and whether on their feet. */
static int there(const P2eWorld *w, uint32_t slot) { return !party(w) || p2e_enabled(w, body(w, slot)); }
static int standing(const P2eWorld *w, uint32_t slot) { return there(w, slot) && var(w, health_of(slot)) > 0; }
static int anyone_standing(const P2eWorld *w) { return standing(w, 0) || (party(w) && standing(w, 1)); }

/* Who holds the menu, the talk or the turn. */
static uint32_t lead(const P2eWorld *w) { return party(w) ? (uint32_t)var(w, P2E_PARTY_LEAD_VAR) & 1u : 0u; }

static void set_lead(P2eWorld *w, uint32_t slot)
{
    if (party(w)) set(w, P2E_PARTY_LEAD_VAR, (int32_t)slot);
}

static void pass_lead(P2eWorld *w)
{
    const uint32_t other = lead(w) ^ 1u;
    if (party(w) && standing(w, other)) set_lead(w, other);
}

/* The closest enabled entity with `tag` within `reach` of a player's body. */
static uint32_t nearest(P2eWorld *w, uint32_t slot, const char *tag, int reach)
{
    const uint32_t hash = p2e_hash(tag);
    const float *from = p2e_position(w, body(w, slot));
    uint32_t e = P2E_NONE, best = P2E_NONE;
    float closest = 0.0f;
    while ((e = p2e_find(w, hash, e)) != P2E_NONE) {
        const float *at = p2e_position(w, e);
        const float d = (at[0] - from[0]) * (at[0] - from[0]) + (at[1] - from[1]) * (at[1] - from[1]);
        if (!p2e_enabled(w, e) || !near_enough(at, from, reach) || (best != P2E_NONE && d >= closest)) continue;
        best = e;
        closest = d;
    }
    return best;
}

static void derive(P2eWorld *w)
{
    int attack = BASE_ATTACK, defense = 0;
    const Gear *gear;
    uint32_t name;
    if (p2e_equipped(w, P2E_SLOT_WEAPON, &name) && (gear = gear_of(name)) != 0) attack += gear->attack;
    if (p2e_equipped(w, P2E_SLOT_ARMOR, &name) && (gear = gear_of(name)) != 0) defense += gear->defense;
    set(w, V_ATTACK, attack);
    set(w, V_DEFENSE, defense);
}

static void hurt(P2eWorld *w, uint32_t slot, int attack)
{
    const int damage = attack - var(w, V_DEFENSE) > 1 ? attack - var(w, V_DEFENSE) : 1;
    const int left = var(w, health_of(slot)) - damage;
    set(w, health_of(slot), left > 0 ? left : 0);
    set(w, V_TAKEN, damage);
    say(w, "say-taken");
    if (left > 0) return;
    if (!anyone_standing(w)) set(w, V_MODE, MODE_FALLEN);
    else say(w, "say-down");
}

/* --- Messages and effects ------------------------------------------------- */

/* `ref` is a sound to play; param[0] how many steps to stay, 0 for ever. */
static void note_start(P2eWorld *w, P2eScript *self)
{
    if (self->ref != P2E_NONE) p2e_play_sound(w, self->ref);
}

static void note_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)dt;
    if (self->param[0] > 0.0f && ++self->state.i[0] >= (int)self->param[0]) p2e_despawn(w, self->entity);
}

/* --- Title and ending ----------------------------------------------------- */

static void new_game(P2eWorld *w, int rules)
{
    const int32_t seats = var(w, P2E_PARTY_VAR); /* who is playing, which is the server's */
    uint32_t i, name;
    for (i = 0; i < P2E_VARS; i++) set(w, i, 0);
    set(w, P2E_PARTY_VAR, seats);
    if (seats) set(w, V_HP2, MAX_HP);
    while (p2e_item_held(w, 0, &name))
        if (!p2e_item_take(w, name, 255)) break;
    set_quest(w, 0);
    p2e_item_give(w, p2e_hash("reed_knife"), 1);
    p2e_equip(w, p2e_hash("reed_knife"));
    p2e_item_give(w, p2e_hash("tonic"), 1);
    set(w, V_RULES, rules);
    set(w, V_HP, MAX_HP);
}

/* A party does not save, so has nothing to continue: the second title row. */
static void hide_continue(P2eWorld *w)
{
    const uint32_t tag = p2e_hash("title");
    const uint32_t row = p2e_find(w, tag, p2e_find(w, tag, P2E_NONE));
    if (party(w) && row != P2E_NONE) p2e_despawn(w, row);
}

static void title_start(P2eWorld *w, P2eScript *self)
{
    (void)self;
    set(w, V_PLACE, PLACE_TITLE);
    hide_continue(w);
}

/* `ref` is the village. */
static void title_update(P2eWorld *w, P2eScript *self, float dt)
{
    int32_t *page = &self->state.i[0];
    uint32_t chosen;
    (void)dt;
    if (*page == 1 && (p2e_pressed(w) & P2E_PAD_CIRCLE)) {
        *page = 0;
        show(w, "rules", 0);
        show(w, "rules-help", 0);
        show(w, "title", 1);
        hide_continue(w);
        return;
    }
    chosen = p2e_menu_update(w, p2e_hash(*page ? "rules" : "title"), kFocus);
    if (chosen == P2E_NONE) return;
    if (*page) {
        new_game(w, chosen == p2e_find(w, p2e_hash("rules"), P2E_NONE) ? RULES_REAL : RULES_TURNS);
        p2e_load_scene(w, self->ref);
    } else if (chosen == p2e_find(w, p2e_hash("title"), P2E_NONE)) {
        *page = 1;
        show(w, "title", 0);
        show(w, "rules", 1);
        show(w, "rules-help", 1);
    } else {
        p2e_request_load(w, 0);
    }
}

static void title_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    (void)self;
    if (e->name == P2E_EVENT_NOT_LOADED) say(w, "say-nosave");
}

static void ending_start(P2eWorld *w, P2eScript *self)
{
    (void)self;
    set(w, V_PLACE, PLACE_ENDING);
    show(w, var(w, V_RULES) == RULES_TURNS ? "end-turns" : "end-real", 1);
    show(w, var(w, V_CHOICE) == 2 ? "end-tonics" : "end-coat", 1);
}

/* `ref` is the title screen. */
static void ending_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)dt;
    if (++self->state.i[0] > 60 && (p2e_pressed(w) & P2E_PAD_CROSS)) p2e_load_scene(w, self->ref);
}

/* --- The village and the vault --------------------------------------------- */

/* Controller state: where the player is held, the mode it last saw, for how
 * many steps, the strike cooldown and how long the foe stays on show. */
enum { S_X, S_Y, S_MODE, S_STEPS, S_COOLDOWN, S_FOE_STEPS, S_X2, S_Y2, S_COOLDOWN2, S_BITS };
/* S_BITS, two players only: who was in the level, whether the second stood on a
 * door and whether it moved. */
#define BIT_THERE(slot) (1 << (slot))
#define BIT_DOOR 4
#define BIT_MOVED 8

/* param[0] is the place; `ref` is where falling leads. */
static void field_start(P2eWorld *w, P2eScript *self)
{
    const int place = (int)self->param[0];
    uint32_t slot;
    set(w, V_PLACE, place);
    set(w, V_MODE, MODE_WALK);
    set(w, V_FOE, 0);
    set(w, V_GRACE, 0);
    for (slot = 0; slot < players(w); slot++)
        if (var(w, health_of(slot)) <= 0) set(w, health_of(slot), MAX_HP);
    if (place == PLACE_VAULT && (quest(w) == 1 || quest(w) == 2)) set_quest(w, 3);
    derive(w);
    for (slot = 0; slot < players(w); slot++) {
        const float *at = p2e_position(w, body(w, slot));
        self->state.f[slot ? S_X2 : S_X] = at[0];
        self->state.f[slot ? S_Y2 : S_Y] = at[1];
    }
}

/* Stands a downed partner within reach on their feet. */
static int help_up(P2eWorld *w, uint32_t slot)
{
    const uint32_t other = slot ^ 1u;
    if (!party(w) || !there(w, other) || var(w, health_of(other)) > 0 ||
        !near_enough(p2e_position(w, body(w, slot)), p2e_position(w, body(w, other)), USE_REACH)) return 0;
    set(w, health_of(other), HELP_HP);
    say(w, "say-up");
    return 1;
}

static void strike(P2eWorld *w, P2eScript *self, uint32_t slot)
{
    int32_t *cooldown = &self->state.i[slot ? S_COOLDOWN2 : S_COOLDOWN];
    uint32_t slash, foe;
    if (var(w, V_RULES) != RULES_REAL || *cooldown) return;
    slash = p2e_find(w, p2e_hash("slash"), P2E_NONE);
    foe = nearest(w, slot, "foe", STRIKE_REACH);
    *cooldown = STRIKE_STEPS;
    if (slash != P2E_NONE) {
        const float *at = p2e_position(w, foe != P2E_NONE ? foe : body(w, slot));
        float *to;
        p2e_activate(w, slash);
        to = p2e_position(w, slash);
        to[0] = at[0];
        to[1] = at[1];
    }
    if (foe != P2E_NONE) {
        p2e_send(w, foe, p2e_hash("hit"), var(w, V_ATTACK));
        self->state.i[S_FOE_STEPS] = 180;
    }
}

static void walk(P2eWorld *w, P2eScript *self)
{
    uint32_t slot, near;
    if (self->state.i[S_COOLDOWN] > 0) self->state.i[S_COOLDOWN]--;
    if (self->state.i[S_COOLDOWN2] > 0) self->state.i[S_COOLDOWN2]--;
    if (var(w, V_GRACE) > 0) set(w, V_GRACE, var(w, V_GRACE) - 1);
    if (self->state.i[S_FOE_STEPS] > 0 && --self->state.i[S_FOE_STEPS] == 0) set(w, V_FOE, 0);
    for (slot = 0; slot < players(w); slot++) {
        const uint32_t pressed = p2e_actor_pressed(w, slot);
        if (party(w) && !standing(w, slot)) continue;
        if (pressed & P2E_PAD_TRIANGLE) {
            set_lead(w, slot);
            open_bag(w, MODE_BAG);
            return;
        }
        if (!(pressed & P2E_PAD_CROSS) || help_up(w, slot)) continue;
        near = nearest(w, slot, "use", USE_REACH);
        if (near != P2E_NONE) {
            set_lead(w, slot);
            p2e_send(w, near, p2e_hash("use"), 0);
            return;
        }
        strike(w, self, slot);
    }
}

static void talk(P2eWorld *w)
{
    const uint32_t count = p2e_dialogue_choices(w), tag = p2e_hash("choice");
    uint32_t e = P2E_NONE, at = 0, chosen;
    if (!p2e_dialogue_open(w)) {
        set(w, V_MODE, MODE_WALK);
        return;
    }
    while ((e = p2e_find(w, tag, e)) != P2E_NONE) set_shown(w, e, at++ < count);
    if (count) {
        chosen = p2e_actor_menu_update(w, lead(w), tag, kFocus);
        if (chosen != P2E_NONE) p2e_dialogue_choose(w, place_in(w, "choice", chosen));
    } else if (p2e_actor_pressed(w, lead(w)) & P2E_PAD_CROSS) {
        p2e_dialogue_advance(w);
    }
}

static void use_item(P2eWorld *w, uint32_t row, int fighting)
{
    const uint32_t mine = health_of(lead(w)); /* a tonic heals who holds the bag */
    const Gear *gear;
    uint32_t name;
    if (!p2e_item_held(w, row, &name)) return;
    gear = gear_of(name);
    if (gear && gear->heal) {
        const int health = var(w, mine) + gear->heal;
        if (var(w, mine) >= MAX_HP) {
            say(w, "say-well");
            return;
        }
        p2e_item_take(w, name, 1);
        set(w, mine, health < MAX_HP ? health : MAX_HP);
        say(w, "say-healed");
        if (fighting) set(w, V_MODE, MODE_REPLY);
    } else if (fighting) {
        say(w, "say-busy");
    } else if (!p2e_equip(w, name)) {
        say(w, "say-keep");
    }
}

static void bag(P2eWorld *w, int fighting)
{
    const uint32_t tag = p2e_hash("row");
    uint32_t e = P2E_NONE, worn = P2E_NONE, row = 0, name, chosen;
    if (p2e_actor_pressed(w, lead(w)) & (P2E_PAD_TRIANGLE | P2E_PAD_CIRCLE)) {
        set(w, V_MODE, fighting ? MODE_COMMAND : MODE_WALK);
        return;
    }
    while ((e = p2e_find(w, tag, e)) != P2E_NONE) {
        if (row < BAG_ROWS) {
            const int held = p2e_item_held(w, row, &name);
            uint32_t equipped = 0;
            int on = 0, slot;
            for (slot = P2E_SLOT_WEAPON; held && slot <= P2E_SLOT_ACCESSORY; slot++)
                on |= p2e_equipped(w, (uint32_t)slot, &equipped) && equipped == name;
            set_shown(w, e, held);
            worn = p2e_find(w, p2e_hash("worn"), worn);
            if (worn != P2E_NONE) set_shown(w, worn, on);
        } else {
            /* A party neither saves nor leaves for the title by itself. */
            set_shown(w, e, row == ROW_CLOSE || (!fighting && !party(w)));
        }
        row++;
    }
    chosen = p2e_actor_menu_update(w, lead(w), tag, kFocus);
    if (chosen == P2E_NONE) return;
    row = place_in(w, "row", chosen);
    if (row < BAG_ROWS) use_item(w, row, fighting);
    else if (row == ROW_SAVE) p2e_request_save(w, 0);
    else if (row == ROW_CLOSE) set(w, V_MODE, fighting ? MODE_COMMAND : MODE_WALK);
    /* The row between them leaves through its own "quit" script. */
}

static void command(P2eWorld *w)
{
    const uint32_t foe = (uint32_t)var(w, V_FOE) - 1u;
    uint32_t chosen;
    if (!p2e_health(w, foe)) {
        set(w, V_MODE, MODE_WALK);
        return;
    }
    show(w, "command", 1);
    chosen = p2e_actor_menu_update(w, lead(w), p2e_hash("command"), kFocus);
    if (chosen == P2E_NONE) return;
    switch (place_in(w, "command", chosen)) {
    case 0:
        p2e_send(w, foe, p2e_hash("hit"), var(w, V_ATTACK));
        set(w, V_MODE, MODE_REPLY);
        break;
    case 1: open_bag(w, MODE_BATTLE_BAG); break;
    default:
        set(w, V_MODE, MODE_WALK);
        set(w, V_GRACE, GRACE_STEPS);
        set(w, V_FOE, 0);
        say(w, "say-fled");
    }
}

static void reply(P2eWorld *w, P2eScript *self)
{
    const uint32_t foe = (uint32_t)var(w, V_FOE) - 1u;
    if (self->state.i[S_STEPS] < REPLY_STEPS) return;
    if (!p2e_health(w, foe)) {
        set(w, V_MODE, MODE_WALK);
        set(w, V_FOE, 0);
        return;
    }
    set(w, V_MODE, MODE_COMMAND);
    p2e_send(w, foe, p2e_hash("strike"), (int32_t)lead(w)); /* which may end it in MODE_FALLEN */
}

/* What only two players see: who is who, who leads, who is away or down. */
static void present_party(P2eWorld *w)
{
    static const char *const kAway[] = {"away-1", "away-2"}, *const kDown[] = {"down-1", "down-2"};
    static const char *const kTalk[] = {"talk-1", "talk-2"}, *const kTurn[] = {"turn-1", "turn-2"},
                             *const kBag[] = {"bag-1", "bag-2"};
    const int mode = var(w, V_MODE), open = mode == MODE_BAG || mode == MODE_BATTLE_BAG;
    const int talking = mode == MODE_TALK && p2e_dialogue_open(w);
    uint32_t slot;
    for (slot = 0; slot < 2; slot++) {
        const int mine = lead(w) == slot, down = there(w, slot) && var(w, health_of(slot)) <= 0;
        const uint32_t label = p2e_find(w, p2e_hash(kDown[slot]), P2E_NONE);
        show(w, kAway[slot], !there(w, slot));
        show(w, kTalk[slot], mine && talking);
        show(w, kTurn[slot], mine && (mode == MODE_COMMAND || mode == MODE_REPLY));
        show(w, kBag[slot], mine && open);
        if (label == P2E_NONE) continue;
        set_shown(w, label, down && !open);
        if (down) {
            const float *at = p2e_position(w, body(w, slot));
            float *to = p2e_position(w, label);
            to[0] = at[0] - 32.0f;
            to[1] = at[1] - 36.0f;
        }
    }
    show(w, "hud-hp", 0);
    show(w, "coop-hp", 1);
    show(w, "coop-bag-hp", open);
}

/* Shows what belongs to the mode. */
static void present(P2eWorld *w)
{
    const int mode = var(w, V_MODE), open = mode == MODE_BAG || mode == MODE_BATTLE_BAG;
    const uint32_t foe = var(w, V_FOE) ? (uint32_t)var(w, V_FOE) - 1u : P2E_NONE;
    const int shown = foe != P2E_NONE && p2e_health(w, foe) && mode != MODE_BAG && mode != MODE_BATTLE_BAG;
    /* The last line closes a tick before the mode changes: no empty box. */
    show(w, "talk-ui", mode == MODE_TALK && p2e_dialogue_open(w));
    if (mode != MODE_TALK || !p2e_dialogue_open(w)) show(w, "choice", 0);
    show(w, "bag-ui", open);
    show(w, "bag-hp", open && !party(w));
    if (!open) {
        show(w, "row", 0);
        show(w, "worn", 0);
    }
    show(w, "command-ui", mode == MODE_COMMAND);
    if (mode != MODE_COMMAND) show(w, "command", 0);
    set(w, V_FOE_HP, foe != P2E_NONE ? (int32_t)p2e_health(w, foe) : 0);
    set(w, V_FOE_MAX, foe != P2E_NONE ? (int32_t)p2e_health_max(w, foe) : 0);
    show(w, "foe-ui", shown);
    show(w, "name-crab", shown && var(w, V_FOE_KIND) == 0);
    show(w, "name-moth", shown && var(w, V_FOE_KIND) == 1);
    show(w, "name-king", shown && var(w, V_FOE_KIND) == KING);
    if (party(w)) present_party(w);
}

/* The engine always moves a player, so put it back outside MODE_WALK, and a
 * downed one always. */
static void hold(P2eWorld *w, P2eScript *self, uint32_t slot, int mode)
{
    float *at = p2e_position(w, body(w, slot)), *pin = &self->state.f[slot ? S_X2 : S_X];
    if (party(w)) {
        /* One who has just come back stands where the server put them. */
        const int back = there(w, slot) && !(self->state.i[S_BITS] & BIT_THERE(slot));
        self->state.i[S_BITS] &= ~BIT_THERE(slot);
        if (there(w, slot)) self->state.i[S_BITS] |= BIT_THERE(slot);
        if (back) {
            pin[0] = at[0];
            pin[1] = at[1];
        }
    }
    if (slot) self->state.i[S_BITS] &= ~BIT_MOVED;
    if (mode == MODE_WALK && (!party(w) || var(w, health_of(slot)) > 0)) {
        if (slot && (pin[0] != at[0] || pin[1] != at[1])) self->state.i[S_BITS] |= BIT_MOVED;
        pin[0] = at[0];
        pin[1] = at[1];
    } else {
        at[0] = pin[0];
        at[1] = pin[1];
    }
}

/* The runtime fires triggers for the first player: the second's doors are here. */
static void second_at_door(P2eWorld *w, P2eScript *self)
{
    const uint32_t tag = p2e_hash("door");
    uint32_t e = P2E_NONE, on = P2E_NONE;
    if (standing(w, 1))
        while ((e = p2e_find(w, tag, e)) != P2E_NONE)
            if (p2e_actor_inside(w, 1, e)) on = e;
    if (on != P2E_NONE && !(self->state.i[S_BITS] & BIT_DOOR)) p2e_send(w, on, p2e_hash("enter"), 0);
    self->state.i[S_BITS] &= ~BIT_DOOR;
    if (on != P2E_NONE) self->state.i[S_BITS] |= BIT_DOOR;
}

static void field_update(P2eWorld *w, P2eScript *self, float dt)
{
    const uint32_t player = p2e_player(w);
    const int mode = var(w, V_MODE);
    uint32_t slot;
    (void)dt;
    for (slot = 0; slot < players(w); slot++) hold(w, self, slot, mode);
    if (party(w)) {
        /* Whoever led may have fallen or left; so may the last on their feet. */
        if (!standing(w, lead(w))) pass_lead(w);
        if (mode != MODE_FALLEN && !anyone_standing(w)) set(w, V_MODE, MODE_FALLEN);
    }
    if (var(w, V_MODE) != self->state.i[S_MODE]) {
        self->state.i[S_MODE] = var(w, V_MODE);
        self->state.i[S_STEPS] = 0;
    }
    self->state.i[S_STEPS]++;
    derive(w);
    switch (var(w, V_MODE)) {
    case MODE_WALK:
        walk(w, self);
        if (party(w) && var(w, V_MODE) == MODE_WALK) second_at_door(w, self);
        break;
    case MODE_TALK: talk(w); break;
    case MODE_BAG: bag(w, 0); break;
    case MODE_BATTLE_BAG: bag(w, 1); break;
    case MODE_COMMAND: command(w); break;
    case MODE_REPLY: reply(w, self); break;
    default:
        if (self->state.i[S_STEPS] == 1) {
            set(w, V_FALLS, var(w, V_FALLS) + 1);
            set(w, V_FOE, 0);
            say(w, "say-fell");
        } else if (self->state.i[S_STEPS] == 120) {
            for (slot = 0; slot < players(w); slot++) set(w, health_of(slot), MAX_HP);
            p2e_load_scene(w, self->ref);
        }
    }
    present(w);
    if (!party(w)) {
        p2e_set_clip(w, player, var(w, V_MODE) == MODE_WALK ? P2E_NONE : P2E_CLIP_IDLE);
        return;
    }
    p2e_set_clip(w, player, var(w, V_MODE) == MODE_WALK && standing(w, 0) ? P2E_NONE : P2E_CLIP_IDLE);
    /* The second body has no walk of its own to animate. */
    p2e_set_clip(w, body(w, 1),
                 var(w, V_MODE) == MODE_WALK && (self->state.i[S_BITS] & BIT_MOVED) ? P2E_CLIP_RUN : P2E_CLIP_IDLE);
}

static void field_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    (void)self;
    if (e->name == P2E_EVENT_SAVED) say(w, e->value == P2E_SAVE_OK ? "say-saved" : "say-unsaved");
}

/* The bag's "quit" row. `ref` is the title screen. */
static void quit_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == P2E_EVENT_ACTIVATE) p2e_load_scene(w, self->ref);
}

/* --- People, chests, doors ------------------------------------------------- */

/* param[0]: 0 Anwe, 1 Tobin. Anwe's `ref` is the ending. */
static void person_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    const int tobin = self->param[0] > 0.5f;
    const uint32_t stage = quest(w);
    const char *talk_with;
    if (e->name == p2e_hash("use")) {
        if (tobin) talk_with = stage == 0 ? "tobin_early" : var(w, V_CHOICE) ? "tobin_after" : "tobin_offer";
        else if (stage == 255) talk_with = "anwe_done";
        else if (p2e_item_count(w, p2e_hash("clapper"))) talk_with = "anwe_end";
        else talk_with = stage == 0 ? "anwe_offer" : "anwe_wait";
        self->state.i[0] = !tobin && stage != 255 && p2e_item_count(w, p2e_hash("clapper"));
        if (p2e_dialogue_start(w, self->entity, p2e_hash(talk_with))) set(w, V_MODE, MODE_TALK);
    } else if (e->name == P2E_EVENT_DIALOGUE_END) {
        if (tobin && stage == 1 && var(w, V_CHOICE)) set_quest(w, 2);
        if (!tobin && self->state.i[0] && stage == 255) p2e_load_scene(w, self->ref);
    }
}

/* param[0]: which chest, param[1]: 0 two tonics, 1 the spear. */
static void chest_start(P2eWorld *w, P2eScript *self)
{
    if (var(w, V_CHESTS) & (1 << (int)self->param[0])) p2e_set_clip(w, self->entity, P2E_CLIP_RUN);
}

static void chest_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    const int bit = 1 << (int)self->param[0], spear = self->param[1] > 0.5f;
    if (e->name != p2e_hash("use")) return;
    if (var(w, V_CHESTS) & bit) {
        say(w, "say-empty");
    } else if (!p2e_item_give(w, p2e_hash(spear ? "tide_spear" : "tonic"), spear ? 1u : 2u)) {
        say(w, "say-full"); /* it stays shut until there is room */
    } else {
        set(w, V_CHESTS, var(w, V_CHESTS) | bit);
        p2e_set_clip(w, self->entity, P2E_CLIP_RUN);
        say(w, spear ? "say-spear" : "say-tonics");
    }
}

/* `ref` is the scene behind it; param[0] 1 keeps it shut until the quest starts. */
static void door_contact(P2eWorld *w, P2eScript *self, int entered)
{
    if (!entered || var(w, V_MODE) != MODE_WALK) return;
    if (self->param[0] > 0.5f && quest(w) == 0) say(w, "say-sealed");
    else p2e_load_scene(w, self->ref);
}

static void door_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == p2e_hash("enter")) door_contact(w, self, 1);
}

/* --- Foes ------------------------------------------------------------------ */

/* param: kind, which bit of V_BEATEN, how far it strays in pixels, and what it
 * drops (0 nothing, 1 shell mail, 2 a tonic, 3 the clapper). */
enum { F_HOME_X, F_HOME_Y, F_HIT, F_STEP };

static const Foe *stats(const P2eScript *self)
{
    const int kind = (int)self->param[0];
    return &kFoes[kind >= 0 && kind <= KING ? kind : 0];
}

static void foe_start(P2eWorld *w, P2eScript *self)
{
    const float *at = p2e_position(w, self->entity);
    if (var(w, V_BEATEN) & (1 << (int)self->param[1])) {
        p2e_despawn(w, self->entity);
        return;
    }
    p2e_set_health(w, self->entity, stats(self)->health);
    self->state.f[F_HOME_X] = at[0];
    self->state.f[F_HOME_Y] = at[1];
    self->state.i[F_HIT] = stats(self)->period - 30;
}

static void foe_falls(P2eWorld *w, P2eScript *self)
{
    static const char *const kDrop[] = {"shell_mail", "tonic", "clapper"};
    static const char *const kFound[] = {"say-mail", "say-tonic", "say-clapper"};
    const int drop = (int)self->param[3] - 1;
    set(w, V_BEATEN, var(w, V_BEATEN) | (1 << (int)self->param[1]));
    if (drop >= 0 && drop < 3) say(w, p2e_item_give(w, p2e_hash(kDrop[drop]), 1) ? kFound[drop] : "say-full");
    if ((int)self->param[0] == KING && quest(w) != 255) set_quest(w, 4);
    p2e_despawn(w, self->entity);
}

static void foe_update(P2eWorld *w, P2eScript *self, float dt)
{
    const Foe *foe = stats(self);
    float *at = p2e_position(w, self->entity);
    const float *to;
    const float leash = self->param[2];
    uint32_t target = 0;
    int axis;
    (void)dt;
    if (!p2e_health(w, self->entity)) {
        foe_falls(w, self);
        return;
    }
    if (var(w, V_MODE) != MODE_WALK || var(w, V_GRACE)) return;
    if (party(w)) { /* the nearer of those on their feet */
        float closest = 0.0f;
        uint32_t slot, found = P2E_NONE;
        for (slot = 0; slot < 2; slot++) {
            const float *from = p2e_position(w, body(w, slot));
            float d;
            if (!standing(w, slot)) continue;
            d = (at[0] - from[0]) * (at[0] - from[0]) + (at[1] - from[1]) * (at[1] - from[1]);
            if (found != P2E_NONE && d >= closest) continue;
            found = slot;
            closest = d;
        }
        if (found == P2E_NONE) return;
        target = found;
    }
    to = p2e_position(w, body(w, target));
    if (near_enough(at, to, TOUCH_REACH)) {
        if (var(w, V_RULES) == RULES_TURNS) {
            set_lead(w, target);
            set(w, V_MODE, MODE_COMMAND);
            set(w, V_FOE, (int32_t)self->entity + 1);
            set(w, V_FOE_KIND, (int32_t)self->param[0]);
        } else if (++self->state.i[F_HIT] >= foe->period) {
            self->state.i[F_HIT] = 0;
            hurt(w, target, foe->attack);
        }
        return;
    }
    self->state.i[F_HIT] = foe->period - 30; /* the first hit comes half a second after contact */
    if (!near_enough(at, to, SIGHT) || ++self->state.i[F_STEP] < foe->pace) return;
    self->state.i[F_STEP] = 0;
    for (axis = 0; axis < 2; axis++) {
        const float home = self->state.f[F_HOME_X + axis];
        float next = at[axis];
        if (fabsf(to[axis] - next) > 1.5f) next += to[axis] > next ? 1.0f : -1.0f;
        if (next >= home - leash && next <= home + leash) at[axis] = next;
    }
}

static void foe_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    const Foe *foe = stats(self);
    if (e->name == p2e_hash("hit")) {
        const int damage = e->value - foe->defense > 1 ? e->value - foe->defense : 1;
        set(w, V_DEALT, damage);
        set(w, V_FOE, (int32_t)self->entity + 1);
        set(w, V_FOE_KIND, (int32_t)self->param[0]);
        p2e_damage(w, self->entity, (uint32_t)damage);
        say(w, "say-dealt");
    } else if (e->name == p2e_hash("strike")) {
        hurt(w, party(w) ? (uint32_t)e->value & 1u : 0u, foe->attack);
        pass_lead(w);
    }
}

/* On a client: which of the two you are, and who picks on a title screen. */
static void party_view(P2eWorld *w, P2eScript *self, float dt)
{
    (void)self;
    (void)dt;
    if (!party(w)) return;
    show(w, "you-1", p2e_view_slot(w) == 0);
    show(w, "you-2", p2e_view_slot(w) == 1);
    show(w, "pick-1", lead(w) == 0);
    show(w, "pick-2", lead(w) == 1);
}

P2E_REGISTER({.name = "note", .start = note_start, .update = note_update},
             {.name = "title", .start = title_start, .update = title_update, .event = title_event},
             {.name = "ending", .start = ending_start, .update = ending_update},
             {.name = "field", .start = field_start, .update = field_update, .event = field_event},
             {.name = "quit", .event = quit_event},
             {.name = "person", .event = person_event},
             {.name = "chest", .start = chest_start, .event = chest_event},
             {.name = "door", .contact = door_contact, .event = door_event},
             {.name = "foe", .start = foe_start, .update = foe_update, .event = foe_event},
             {.name = "party", .update = party_view, .view = 1});
