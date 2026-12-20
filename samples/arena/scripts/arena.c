/* Foundry Circuit. The rules keep the match in the world and its variables,
 * with the launch mailbox of each of the eight pre-authored projectiles; the
 * view behaviours only show and sound it, so that one script plays alone, on a
 * server and on a client. Side 0 and, in a match of two to four players, the
 * sides after it are people; the other sides are drones. */
#include "p2e/game.h"
#include <math.h>

enum {
    SIDES = 4, HUMANS = 4, POOL = 8, POSTS = 5, LIMIT = 5, AMMO_MAX = 8, RESPAWN = 100,
    /* Variables 0 to 3 are the scores. A client is sent 0 to 47. MATCH is one
     * less than the people in it, so 0 alone and 1 for two. */
    WINNER = 7, PROJECTILES = 12, MATCH = 28, MAILBOX = 48,
    /* A hosted server (p2e/netarena.h) owns the match's life: variable 47 holds
     * bit 16 hosted, bit 17 play has begun and bits 0 to 7 a score limit. A
     * time-up with no single leader is DRAW. */
    MODE = 47, DRAW = 15
};
/* What each person has, and where: the shots and hits only ever rise, and the
 * view tells a new one by that. */
enum { HEALTH, AMMO, WEAPON, RIFLE_KILLS, BOLT_KILLS, DEATHS, RESPAWNS, ARC_SHOTS, PULSE_SHOTS, HITS, HURTS, FIELDS };
static const uint8_t human_var[HUMANS][FIELDS] = {
    {4, 5, 6, 8, 9, 10, 11, 13, 14, 15, 16},
    {17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27},
    /* The third and fourth have room for nine: their kills by each weapon are
     * one variable, and their deaths and respawns another. */
    {29, 30, 31, 36, 36, 37, 37, 32, 33, 34, 35},
    {38, 39, 40, 45, 45, 46, 46, 41, 42, 43, 44},
};
enum { RIFLE, BOLT };

static int hosted(P2eWorld *w) { return (p2e_var(w, MODE) >> 16) & 1; }
static int score_limit(P2eWorld *w)
{
    const int own = p2e_var(w, MODE) & 0xff;
    return own ? own : LIMIT;
}

static uint32_t tagged(P2eWorld *w, const char *tag)
{
    return p2e_find(w, p2e_hash(tag), P2E_NONE);
}

static void show(P2eWorld *w, const char *tag, int on)
{
    const uint32_t entity = tagged(w, tag);
    if (p2e_enabled(w, entity) == on) return;
    if (on) p2e_activate(w, entity);
    else p2e_despawn(w, entity);
}

static void count(P2eWorld *w, uint32_t var, int delta)
{
    p2e_set_var(w, var, p2e_var(w, var) + delta);
}

static int humans(P2eWorld *w)
{
    const int count = (int)p2e_actor_count(w);
    return count < HUMANS ? count : HUMANS;
}

/* One more of `field` for the person on `side`. */
static void tally(P2eWorld *w, int side, int field)
{
    const int high = side >= 2 && (field == BOLT_KILLS || field == RESPAWNS);
    count(w, human_var[side][field], high ? 65536 : 1);
}

static uint32_t fighter(P2eWorld *w, int side)
{
    uint32_t entity = P2E_NONE;
    const uint32_t tag = p2e_hash("arena-bot");
    if (side < humans(w)) return p2e_actor_entity(w, (uint32_t)side);
    while (side-- > 0) {
        entity = p2e_find(w, tag, entity);
        if (entity == P2E_NONE) break;
    }
    return entity;
}

static float distance2(const float *a, const float *b)
{
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x*x + y*y + z*z;
}

static void damage(P2eWorld *w, uint32_t victim, int side, int weapon)
{
    const uint32_t health = p2e_health(w, victim);
    const int person = side < humans(w);
    const uint32_t amount = weapon == RIFLE ? (person ? 48 : 18) : (person ? 86 : 32);
    int hurt = -1, other;
    if (!health || p2e_var(w, WINNER)) return;
    if (p2e_damage(w, victim, amount) == health) return;
    for (other = 0; other < humans(w); other++)
        if (victim == fighter(w, other)) hurt = other;
    if (person) tally(w, side, HITS);
    if (hurt >= 0) tally(w, hurt, HURTS);
    if (p2e_health(w, victim)) return;
    if (person) tally(w, side, weapon == RIFLE ? RIFLE_KILLS : BOLT_KILLS);
    if (hurt >= 0) tally(w, hurt, DEATHS);
    count(w, (uint32_t)side, 1);
    if (p2e_var(w, (uint32_t)side) >= score_limit(w)) p2e_set_var(w, WINNER, side + 1);
}

static void ray(P2eWorld *w, const float *eye, const float *dir, int side)
{
    P2eShot shot;
    const uint32_t me = fighter(w, side);
    const P2eQueryResult hit = side < humans(w) ? p2e_actor_hitscan(w, (uint32_t)side, eye, dir, 24.0f, me, &shot)
                                                : p2e_hitscan(w, eye, dir, 24.0f, me, &shot);
    if (hit == P2E_QUERY_HIT && shot.target != P2E_NONE) damage(w, shot.target, side, RIFLE);
}

/* A saturated pool rejects the launch. No round or cooldown is spent. */
static int launch(P2eWorld *w, const float *eye, const float *dir, int side)
{
    const uint32_t tag = p2e_hash("arena-bolt");
    uint32_t entity = P2E_NONE;
    int slot, k;
    for (slot = 0; slot < POOL; slot++) {
        entity = p2e_find(w, tag, entity);
        if (entity == P2E_NONE) return 0;
        if (!p2e_enabled(w, entity)) {
            float *at = p2e_position(w, entity);
            const uint32_t base = MAILBOX + 2u * (uint32_t)slot;
            /* The direction in hundred thousandths, 18 bits an axis, and the
             * side: two variables. */
            uint32_t to[3];
            p2e_activate(w, entity);
            for (k = 0; k < 3; k++) {
                at[k] = eye[k];
                to[k] = (uint32_t)((int32_t)(dir[k] * 100000.0f) + 100000) & 0x3ffffu;
            }
            p2e_set_var(w, base, (int32_t)(to[0] | to[1] << 18));
            p2e_set_var(w, base + 1u, (int32_t)(to[1] >> 14 | to[2] << 4 | (uint32_t)side << 22));
            count(w, PROJECTILES, 1);
            return 1;
        }
    }
    return 0;
}

static void bolt_start(P2eWorld *w, P2eScript *self)
{
    const uint32_t base = MAILBOX + 2u * (uint32_t)self->param[0];
    const uint32_t low = (uint32_t)p2e_var(w, base), high = (uint32_t)p2e_var(w, base + 1u);
    const uint32_t to[3] = {low & 0x3ffffu, low >> 18 | (high & 0xfu) << 14, high >> 4 & 0x3ffffu};
    int k;
    for (k = 0; k < 3; k++) self->state.f[k] = (float)((int32_t)to[k] - 100000) / 100000.0f;
    self->state.i[3] = (int32_t)(high >> 22 & 3u);
    self->state.i[4] = 100;
}

static void bolt_step(P2eWorld *w, P2eScript *self, float dt)
{
    float *at = p2e_position(w, self->entity);
    const float *dir = self->state.f;
    const float reach = 16.0f * dt;
    const int side = self->state.i[3];
    P2eShot shot;
    int k;
    const P2eQueryResult hit = p2e_hitscan(w, at, dir, reach, fighter(w, side), &shot);
    if (hit == P2E_QUERY_HIT && shot.target != P2E_NONE) damage(w, shot.target, side, BOLT);
    if (hit != P2E_QUERY_MISS || --self->state.i[4] == 0 || p2e_var(w, WINNER)) {
        p2e_despawn(w, self->entity);
        count(w, PROJECTILES, -1);
        return;
    }
    for (k = 0; k < 3; k++) at[k] += dir[k] * reach;
}

static void respawn(P2eWorld *w, uint32_t entity, int side)
{
    const uint32_t tag = p2e_hash("arena-post");
    uint32_t post = P2E_NONE, best = P2E_NONE;
    float clearance = -1.0f;
    int i, other;
    for (i = 0; i < POSTS; i++) {
        float nearest = 10000.0f;
        const float *at;
        post = p2e_find(w, tag, post);
        if (post == P2E_NONE) break;
        at = p2e_position(w, post);
        for (other = 0; other < SIDES; other++) {
            const uint32_t e = fighter(w, other);
            if (other != side && p2e_enabled(w, e) && p2e_health(w, e))
                nearest = fminf(nearest, distance2(at, p2e_position(w, e)));
        }
        if (nearest > clearance) {
            clearance = nearest;
            best = post;
        }
    }
    p2e_activate(w, entity);
    p2e_set_health(w, entity, side < humans(w) ? 100u : 80u);
    if (best != P2E_NONE) {
        const float *at = p2e_position(w, best);
        if (side < humans(w)) p2e_actor_place(w, (uint32_t)side, at, atan2f(at[0], at[2]));
        else {
            float *to = p2e_position(w, entity);
            to[0] = at[0];
            to[1] = at[1];
            to[2] = at[2];
        }
    }
    if (side < humans(w)) {
        tally(w, side, RESPAWNS);
        p2e_set_var(w, human_var[side][AMMO], AMMO_MAX / 2);
    }
}

static void match_start(P2eWorld *w, P2eScript *self)
{
    uint32_t i;
    const int people = humans(w);
    const int32_t mode = p2e_var(w, MODE); /* what a hosting server set before play */
    (void)self;
    for (i = 0; i < P2E_VARS; i++) p2e_set_var(w, i, 0);
    p2e_set_var(w, MODE, mode);
    for (i = 0; i < (uint32_t)people; i++) p2e_set_var(w, human_var[i][AMMO], AMMO_MAX);
    p2e_set_var(w, MATCH, people - 1);
    /* Each person after the first takes a drone's side, from the first drone on. */
    {
        const uint32_t tag = p2e_hash("arena-bot");
        uint32_t bot = P2E_NONE;
        for (i = 1; i < (uint32_t)people; i++) {
            bot = p2e_find(w, tag, bot);
            if (bot != P2E_NONE) p2e_despawn(w, bot);
        }
    }
    for (i = 0; i < SIDES; i++) p2e_set_health(w, fighter(w, (int)i), (int)i < people ? 100u : 80u);
}

/* Each person has no mesh of their own to be seen by: in a match with others a
 * body follows them, turned as they look, gone while they are down. */
static void bodies(P2eWorld *w, P2eScript *self)
{
    const uint32_t tag = p2e_hash("arena-body");
    uint32_t body = P2E_NONE;
    int side;
    if (humans(w) < 2) return;
    for (side = 0; side < humans(w); side++) {
        float *turned = &self->state.f[SIDES + HUMANS + side];
        float eye[3], dir[3], yaw, *at;
        int k;
        body = p2e_find(w, tag, body);
        if (body == P2E_NONE) return;
        if (!p2e_health(w, fighter(w, side)) || !p2e_actor_aim(w, (uint32_t)side, eye, dir)) {
            p2e_despawn(w, body);
            continue;
        }
        if (!p2e_enabled(w, body)) {
            p2e_activate(w, body);
            *turned = 0.0f;
        }
        yaw = atan2f(-dir[0], -dir[2]);
        p2e_rotate(w, body, 1, yaw - *turned);
        *turned = yaw;
        at = p2e_position(w, body);
        for (k = 0; k < 3; k++) at[k] = eye[k];
    }
}

static void shoot(P2eWorld *w, P2eScript *self, int side)
{
    const uint8_t *var = human_var[side];
    const uint32_t pressed = p2e_actor_pressed(w, (uint32_t)side);
    int32_t *cooldown = &self->state.i[SIDES + side];
    float eye[3], dir[3];
    if (!p2e_health(w, fighter(w, side))) return;
    if (pressed & (P2E_PAD_L1 | P2E_PAD_TRIANGLE)) p2e_set_var(w, var[WEAPON], 1 - p2e_var(w, var[WEAPON]));
    if (*cooldown) {
        --*cooldown;
        return;
    }
    if (!(p2e_actor_input(w, (uint32_t)side)->buttons & P2E_PAD_R1) || !p2e_actor_aim(w, (uint32_t)side, eye, dir))
        return;
    if (p2e_var(w, var[WEAPON]) == RIFLE) {
        ray(w, eye, dir, side);
        *cooldown = 13;
        count(w, var[ARC_SHOTS], 1);
    } else {
        if (!p2e_var(w, var[AMMO]) || !launch(w, eye, dir, side)) return;
        count(w, var[AMMO], -1);
        *cooldown = 35;
        count(w, var[PULSE_SHOTS], 1);
    }
}

static void healths(P2eWorld *w)
{
    int side;
    for (side = 0; side < humans(w); side++)
        p2e_set_var(w, human_var[side][HEALTH], (int32_t)p2e_health(w, fighter(w, side)));
}

static void match_step(P2eWorld *w, P2eScript *self, float dt)
{
    int side;
    (void)dt;
    healths(w);
    if (p2e_var(w, WINNER)) {
        bodies(w, self);
        /* The server of a hosted match starts the next; Start restarts only a game of one's own. */
        for (side = 0; side < humans(w) && !hosted(w); side++)
            if (p2e_actor_pressed(w, (uint32_t)side) & P2E_PAD_START) p2e_load_scene(w, P2E_NONE);
        return;
    }
    for (side = 0; side < SIDES; side++) {
        const uint32_t entity = fighter(w, side);
        int32_t *timer = &self->state.i[side];
        if (entity == P2E_NONE || p2e_health(w, entity)) continue;
        if (!*timer) {
            p2e_despawn(w, entity);
            *timer = RESPAWN;
        } else if (--*timer == 0) {
            respawn(w, entity, side);
            /* A respawned actor has a fresh transform after this step. */
            if (side < humans(w)) self->state.i[SIDES + side] = 1;
        }
    }
    for (side = 0; side < humans(w); side++) shoot(w, self, side);
    bodies(w, self);
    healths(w);
}

/* Scouts sample vision on staggered steps. A new target must remain in sight
 * through a reaction delay. A lost target's last position is the next goal. */
static void bot_step(P2eWorld *w, P2eScript *self, float dt)
{
    enum { TICK = 3, TARGET, REACTION, SHOT, REPLAN, PATROL, MEMORY, SALVO };
    const int side = (int)self->param[0];
    const uint32_t me = self->entity;
    float *at = p2e_position(w, me);
    int32_t *s = self->state.i;
    float *goal = self->state.f;
    int i;
    if (!p2e_health(w, me) || p2e_var(w, WINNER)) return;

    if (s[SHOT] > 0) --s[SHOT];
    if (++s[TICK] % 6 == side) {
        int target = 0;
        float closest = 17.0f * 17.0f;
        for (i = 0; i < SIDES; i++) {
            const uint32_t e = fighter(w, i);
            const float *to = p2e_position(w, e);
            P2eShot sight;
            float d2, dir[3];
            int k;
            if (i == side || !to || !p2e_health(w, e) || !p2e_enabled(w, e)) continue;
            d2 = distance2(at, to);
            if (d2 < 0.01f || d2 >= closest) continue;
            for (k = 0; k < 3; k++) dir[k] = to[k] - at[k];
            if (p2e_hitscan(w, at, dir, sqrtf(d2), me, &sight) != P2E_QUERY_HIT || sight.target != e) continue;
            closest = d2;
            target = i + 1;
            for (k = 0; k < 3; k++) goal[k] = to[k];
        }
        if (s[TARGET] != target) s[REACTION] = 0;
        s[TARGET] = target;
        if (target) {
            s[MEMORY] = 18;
            s[REACTION] += s[REACTION] < 6;
            if (s[REACTION] >= 5 && !s[SHOT]) {
                float dir[3] = {goal[0] - at[0], goal[1] - at[1], goal[2] - at[2]};
                const float err = ((s[SALVO]++ % 5) - 2) * 0.013f;
                const float x = dir[0];
                dir[0] += dir[2] * err;
                dir[2] -= x * err;
                dir[1] += sqrtf(closest) * err * 0.4f;
                if (side == 2) {
                    const float length = sqrtf(dir[0]*dir[0] + dir[1]*dir[1] + dir[2]*dir[2]);
                    for (i = 0; i < 3; i++) dir[i] /= length;
                    launch(w, at, dir, side);
                } else ray(w, at, dir, side);
                s[SHOT] = side == 2 ? 50 : 33;
            }
        } else if (s[MEMORY] > 0) --s[MEMORY];
    }

    if (s[REPLAN] > 0) --s[REPLAN];
    if (!s[REPLAN] && p2e_path_status(w, me) != P2E_PATH_PENDING) {
        if (!s[MEMORY]) {
            uint32_t post = P2E_NONE;
            const uint32_t tag = p2e_hash("arena-post");
            const int index = (s[PATROL] + side) % POSTS;
            for (i = 0; i <= index; i++) {
                post = p2e_find(w, tag, post);
                if (post == P2E_NONE) break;
            }
            if (post != P2E_NONE) {
                const float *to = p2e_position(w, post);
                for (i = 0; i < 3; i++) goal[i] = to[i];
                if (distance2(at, goal) < 0.65f) s[PATROL] = (s[PATROL] + 1) % POSTS;
            }
        }
        p2e_path_request(w, me, at, goal);
        s[REPLAN] = 20;
    }
    if (!s[TARGET] || distance2(at, goal) > 3.5f * 3.5f)
        p2e_path_follow(w, me, 2.7f, dt);
}

static void ammo_step(P2eWorld *w, P2eScript *self, float dt)
{
    int32_t *wait = &self->state.i[0];
    int side;
    (void)dt;
    if (p2e_var(w, WINNER)) return;
    if (*wait > 0 && --*wait == 0) p2e_activate(w, self->ref);
    if (*wait) return;
    for (side = 0; side < humans(w); side++) {
        const uint32_t person = fighter(w, side), var = human_var[side][AMMO];
        const float *eye = p2e_position(w, person);
        const int ammo = p2e_var(w, var);
        if (!eye || !p2e_health(w, person) || ammo >= AMMO_MAX) continue;
        if (distance2(eye, p2e_position(w, self->entity)) >= 0.75f * 0.75f) continue;
        p2e_set_var(w, var, ammo + 4 > AMMO_MAX ? AMMO_MAX : ammo + 4);
        p2e_despawn(w, self->ref);
        *wait = 300;
        return;
    }
}

/* --- Views: they read variables and change only the HUD, sound and camera. */

static int my_side(P2eWorld *w)
{
    return p2e_view_slot(w) < HUMANS ? (int)p2e_view_slot(w) : 0;
}

/* The rise of a counter since this view last looked. A restart lowers it. */
static int newly(P2eWorld *w, int field, int32_t *seen)
{
    const int32_t now = p2e_var(w, human_var[my_side(w)][field]);
    const int rose = now > *seen;
    *seen = now;
    return rose;
}

enum { SEEN_ARC, SEEN_PULSE, SEEN_HITS, SEEN_HURTS, FIRING, HITTING, HURTING };

static void view_start(P2eWorld *w, P2eScript *self)
{
    int i;
    static const uint8_t field[4] = {ARC_SHOTS, PULSE_SHOTS, HITS, HURTS};
    for (i = 0; i < 4; i++) (void)newly(w, field[i], &self->state.i[i]);
}

/* A person's own body would be drawn around their camera: this view shrinks it
 * to nothing. Scale is not replicated, so the other client still draws it. */
static void hide_own_body(P2eWorld *w)
{
    const uint32_t tag = p2e_hash("arena-body");
    uint32_t body = p2e_find(w, tag, P2E_NONE);
    int k;
    for (k = 0; k < my_side(w) && body != P2E_NONE; k++) body = p2e_find(w, tag, body);
    if (body != P2E_NONE)
        for (k = 0; k < 3; k++) p2e_scale(w, body)[k] = 0.0f;
}

/* A HUD entity that shows for a few steps. */
static void flash(P2eWorld *w, const char *tag, int32_t *left)
{
    show(w, tag, *left > 0);
    if (*left > 0) --*left;
}

static void view_step(P2eWorld *w, P2eScript *self, float dt)
{
    int32_t *s = self->state.i;
    const int side = my_side(w), people = p2e_var(w, MATCH) + 1, winner = p2e_var(w, WINNER);
    /* Before play begins on a hosted server the body is whole: the level waits. */
    const int lobby = hosted(w) && !((p2e_var(w, MODE) >> 17) & 1) && !winner;
    const int alive = lobby || p2e_var(w, human_var[side][HEALTH]) > 0;
    const int weapon = p2e_var(w, human_var[side][WEAPON]);
    const int drone_won = winner > people && winner <= SIDES;
    static const char *const seats[HUMANS] = {"arena-score-1", "arena-score-2", "arena-score-3", "arena-score-4"};
    static const char *const crowded[2] = {"arena-score-1-all", "arena-score-2-all"};
    static const char *const healths_of[HUMANS] = {"arena-hp", "arena-hp-2", "arena-hp-3", "arena-hp-4"};
    static const char *const launchers[HUMANS] = {"arena-launcher", "arena-launcher-2", "arena-launcher-3",
                                                  "arena-launcher-4"};
    int i;
    (void)dt;
    if (people > 1) hide_own_body(w);
    if (newly(w, ARC_SHOTS, &s[SEEN_ARC])) {
        p2e_play_sound(w, self->ref);
        s[FIRING] = 4;
    }
    if (newly(w, PULSE_SHOTS, &s[SEEN_PULSE])) s[FIRING] = 4;
    if (newly(w, HITS, &s[SEEN_HITS])) s[HITTING] = 9;
    if (newly(w, HURTS, &s[SEEN_HURTS])) s[HURTING] = 12;
    flash(w, "arena-fire", &s[FIRING]);
    flash(w, "arena-hit", &s[HITTING]);
    flash(w, "arena-hurt", &s[HURTING]);
    p2e_set_camera(w, alive ? p2e_actor_entity(w, (uint32_t)side) : tagged(w, "arena-spectator"));

    show(w, "arena-score", people == 1);
    for (i = 0; i < HUMANS; i++) {
        show(w, seats[i], side == i && (i < 2 ? people == 2 : people > 1));
        if (i < 2) show(w, crowded[i], side == i && people > 2);
        show(w, healths_of[i], side == i);
    }
    show(w, "arena-result", winner != 0);
    show(w, "arena-win", winner == side + 1);
    show(w, "arena-lose", drone_won);
    show(w, "arena-draw", winner == DRAW);
    show(w, "arena-rival", winner && winner != DRAW && !drone_won && winner != side + 1);
    show(w, "arena-result-help", winner != 0 && !hosted(w));
    show(w, "arena-down", !winner && !alive);
    show(w, "arena-reticle", !winner && alive);
    if (winner || !alive) return;
    show(w, "arena-rifle", weapon == RIFLE);
    for (i = 0; i < HUMANS; i++) show(w, launchers[i], weapon == BOLT && side == i);
}

/* A second view, for the launcher's sound: a script names one. */
static void pulse_start(P2eWorld *w, P2eScript *self)
{
    (void)newly(w, PULSE_SHOTS, &self->state.i[0]);
}

static void pulse_step(P2eWorld *w, P2eScript *self, float dt)
{
    (void)dt;
    if (newly(w, PULSE_SHOTS, &self->state.i[0])) p2e_play_sound(w, self->ref);
}

P2E_REGISTER(
    {.name = "arena_match", .start = match_start, .update = match_step},
    {.name = "arena_bot", .update = bot_step},
    {.name = "arena_bolt", .start = bolt_start, .update = bolt_step},
    {.name = "arena_ammo", .update = ammo_step},
    {.name = "arena_view", .start = view_start, .update = view_step, .view = 1},
    {.name = "arena_view_pulse", .start = pulse_start, .update = pulse_step, .view = 1}
);
