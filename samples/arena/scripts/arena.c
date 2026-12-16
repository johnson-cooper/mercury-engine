/* Foundry Circuit. Match state lives in the world, including the launch
 * mailbox for each of the eight pre-authored projectile entities. */
#include "p2e/game.h"
#include <math.h>

enum {
    SIDES = 4, POOL = 8, POSTS = 5, LIMIT = 5, AMMO_MAX = 8, RESPAWN = 100,
    HEALTH = 4, AMMO, WEAPON, WINNER, RIFLE_KILLS, BOLT_KILLS, PLAYER_DEATHS,
    PLAYER_RESPAWNS, PROJECTILES, MAILBOX = 16
};
enum { RIFLE, BOLT };
enum { FIRE, HIT, HURT, FLASHES };
static const char *const flashes[FLASHES] = {"arena-fire", "arena-hit", "arena-hurt"};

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

static void flash(P2eWorld *w, int kind, int ticks)
{
    p2e_set_var(w, MAILBOX - FLASHES + kind, ticks);
    show(w, flashes[kind], 1);
}

static uint32_t fighter(P2eWorld *w, int side)
{
    uint32_t entity = P2E_NONE;
    const uint32_t tag = p2e_hash("arena-bot");
    if (!side) return p2e_player(w);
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
    const uint32_t amount = weapon == RIFLE ? (side ? 18 : 48) : (side ? 32 : 86);
    if (!health || p2e_var(w, WINNER)) return;
    if (p2e_damage(w, victim, amount) == health) return;
    if (!side) flash(w, HIT, 9);
    if (victim == p2e_player(w)) flash(w, HURT, 12);
    if (p2e_health(w, victim)) return;
    if (!side) count(w, weapon == RIFLE ? RIFLE_KILLS : BOLT_KILLS, 1);
    if (victim == p2e_player(w)) count(w, PLAYER_DEATHS, 1);
    count(w, (uint32_t)side, 1);
    if (p2e_var(w, (uint32_t)side) >= LIMIT) p2e_set_var(w, WINNER, side + 1);
}

static void ray(P2eWorld *w, const float *eye, const float *dir, int side)
{
    P2eShot shot;
    if (p2e_hitscan(w, eye, dir, 24.0f, fighter(w, side), &shot) == P2E_QUERY_HIT && shot.target != P2E_NONE)
        damage(w, shot.target, side, RIFLE);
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
            const uint32_t base = MAILBOX + 4u * (uint32_t)slot;
            p2e_activate(w, entity);
            for (k = 0; k < 3; k++) {
                at[k] = eye[k];
                p2e_set_var(w, base + (uint32_t)k, (int32_t)(dir[k] * 100000.0f));
            }
            p2e_set_var(w, base + 3u, side);
            count(w, PROJECTILES, 1);
            return 1;
        }
    }
    return 0;
}

static void bolt_start(P2eWorld *w, P2eScript *self)
{
    const uint32_t base = MAILBOX + 4u * (uint32_t)self->param[0];
    int k;
    for (k = 0; k < 3; k++) self->state.f[k] = (float)p2e_var(w, base + (uint32_t)k) / 100000.0f;
    self->state.i[3] = p2e_var(w, base + 3u);
    self->state.i[4] = 100;
    if (!self->state.i[3]) p2e_play_sound(w, self->ref);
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
    p2e_set_health(w, entity, side ? 80u : 100u);
    if (best != P2E_NONE) {
        const float *at = p2e_position(w, best);
        if (!side) p2e_place_fps_player(w, at, atan2f(at[0], at[2]));
        else {
            float *to = p2e_position(w, entity);
            to[0] = at[0];
            to[1] = at[1];
            to[2] = at[2];
        }
    }
    if (!side) {
        count(w, PLAYER_RESPAWNS, 1);
        p2e_set_var(w, AMMO, AMMO_MAX / 2);
    }
}

static void match_start(P2eWorld *w, P2eScript *self)
{
    uint32_t i;
    (void)self;
    for (i = 0; i < 64; i++) p2e_set_var(w, i, 0);
    p2e_set_var(w, AMMO, AMMO_MAX);
    for (i = 0; i < SIDES; i++) p2e_set_health(w, fighter(w, (int)i), i ? 80u : 100u);
}

static void match_step(P2eWorld *w, P2eScript *self, float dt)
{
    const uint32_t player = p2e_player(w), pressed = p2e_pressed(w);
    const int winner = p2e_var(w, WINNER);
    int32_t *cooldown = &self->state.i[SIDES];
    int side, i;
    (void)dt;
    for (i = 0; i < FLASHES; i++) {
        const uint32_t var = MAILBOX - FLASHES + (uint32_t)i;
        if (p2e_var(w, var) > 0 && p2e_var(w, var) <= 1) show(w, flashes[i], 0);
        if (p2e_var(w, var)) count(w, var, -1);
    }
    p2e_set_var(w, HEALTH, (int32_t)p2e_health(w, player));
    if (winner) {
        show(w, "arena-result", 1);
        show(w, winner == 1 ? "arena-win" : "arena-lose", 1);
        show(w, "arena-result-help", 1);
        show(w, "arena-down", 0);
        show(w, "arena-reticle", 0);
        if (pressed & P2E_PAD_START) p2e_load_scene(w, P2E_NONE);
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
            if (!side) *cooldown = 1;
        }
    }
    show(w, "arena-down", !p2e_health(w, player));
    show(w, "arena-reticle", p2e_health(w, player) != 0);
    if (!p2e_health(w, player)) return;
    if (pressed & (P2E_PAD_L1 | P2E_PAD_TRIANGLE)) p2e_set_var(w, WEAPON, 1 - p2e_var(w, WEAPON));
    show(w, "arena-rifle", p2e_var(w, WEAPON) == RIFLE);
    show(w, "arena-launcher", p2e_var(w, WEAPON) == BOLT);
    if (*cooldown) {
        --*cooldown;
    } else if (p2e_input(w)->buttons & P2E_PAD_R1) {
        float eye[3], dir[3];
        if (!p2e_aim(w, eye, dir)) return;
        if (p2e_var(w, WEAPON) == RIFLE) {
            ray(w, eye, dir, 0);
            p2e_play_sound(w, self->ref);
            *cooldown = 13;
        } else {
            if (!p2e_var(w, AMMO) || !launch(w, eye, dir, 0)) return;
            count(w, AMMO, -1);
            *cooldown = 35;
        }
        flash(w, FIRE, 4);
    }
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
    const uint32_t player = p2e_player(w);
    const float *eye = p2e_position(w, player);
    const int ammo = p2e_var(w, AMMO);
    int32_t *wait = &self->state.i[0];
    (void)dt;
    if (p2e_var(w, WINNER)) return;
    if (*wait > 0 && --*wait == 0) p2e_activate(w, self->ref);
    if (*wait || !eye || !p2e_health(w, player) || ammo >= AMMO_MAX) return;
    if (distance2(eye, p2e_position(w, self->entity)) >= 0.75f * 0.75f) return;
    p2e_set_var(w, AMMO, ammo + 4 > AMMO_MAX ? AMMO_MAX : ammo + 4);
    p2e_despawn(w, self->ref);
    *wait = 300;
}

P2E_REGISTER(
    {.name = "arena_match", .start = match_start, .update = match_step},
    {.name = "arena_bot", .update = bot_step},
    {.name = "arena_bolt", .start = bolt_start, .update = bolt_step},
    {.name = "arena_ammo", .update = ammo_step}
);
