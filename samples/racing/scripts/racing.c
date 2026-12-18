/* Sunspur Circuit: the behaviours of the racing template (p2e/game.h).
 *
 * One scene holds the start menu, the race and the results. The director starts
 * in the menu; RACE takes away nothing but the menu, counts down and gives the
 * cars control. After the last lap the results show the order and times, and the
 * best lap is saved. Restarting and going back to the menu reload the scene.
 * The pad drives the red car (the engine's own controls); the other three are
 * the engine's computer drivers. A car that hits a wall hard stalls: it coasts
 * for a moment with no engine, brakes or steering, so careless driving costs
 * time. */
#include <math.h>
#include "p2e/game.h"
#include "p2e/save.h"

/* The HUD text shows these; keep the numbers, the scene uses them. */
enum {
    V_SCREEN,   /* what the next start of the scene does: 0 the menu, 1 a race */
    V_BOOTED,   /* the save has been asked for */
    V_BEST,     /* best lap in steps, 0 none */
    V_TRACK,    /* the track the best lap was driven on */
    V_LAP, V_LAPS, V_PLACE, V_CARS,
    V_TIME,     /* m, s, s, hundredths, hundredths: 8..12 */
    V_BEST_TEXT = V_TIME + 5, /* 13..17 */
    V_COUNT = V_BEST_TEXT + 5, /* 18 */
    V_STATE,    /* one of the states below, for the tests */
    V_RESULT    /* five digits for each car: 20..39 */
};
enum { STATE_MENU, STATE_COUNTDOWN, STATE_RACE, STATE_RESULTS };

#define CARS 4
#define SKIDS 48
#define STEP_GO 210        /* of the countdown: 3 at 30, 2 at 90, 1 at 150 */
#define GO_SHOWN 60
#define MENU_WAIT 90       /* before the results take a press */
#define SKID_SIDE 3.0f     /* metres a second sideways that leaves marks */
#define KNOCK_SPEED 2.0f   /* lost in one step without braking: a hit */
#define STALL 45           /* steps without control after one */
#define RECOVERY 45        /* steps after a stall in which there is no other */
#define ROW_Y 168.0f
#define ROW_STEP 34.0f

static void set(P2eWorld *w, uint32_t v, int32_t value) { p2e_set_var(w, v, value); }
static int32_t var(const P2eWorld *w, uint32_t v) { return p2e_var(w, v); }

static uint32_t tagged(const P2eWorld *w, const char *tag) { return p2e_find(w, p2e_hash(tag), P2E_NONE); }

static void show_entity(P2eWorld *w, uint32_t e, int shown)
{
    if (e == P2E_NONE) return;
    if (!shown) {
        if (p2e_enabled(w, e)) p2e_despawn(w, e);
    } else if (!p2e_enabled(w, e)) {
        p2e_activate(w, e);
    }
}

static void show(P2eWorld *w, const char *tag, int shown)
{
    const uint32_t hash = p2e_hash(tag);
    uint32_t e = P2E_NONE;
    while ((e = p2e_find(w, hash, e)) != P2E_NONE) show_entity(w, e, shown);
}

/* "car0" to "car3", and "car0-name" and so on. */
static uint32_t numbered(const P2eWorld *w, const char *stem, int n, const char *rest)
{
    char tag[24];
    int i = 0, k;
    for (k = 0; stem[k]; k++) tag[i++] = stem[k];
    tag[i++] = (char)('0' + n);
    for (k = 0; rest[k]; k++) tag[i++] = rest[k];
    tag[i] = 0;
    return tagged(w, tag);
}

static void sound(P2eWorld *w, const char *tag)
{
    const uint32_t e = tagged(w, tag);
    if (e != P2E_NONE) p2e_send(w, e, p2e_hash("play"), 0);
}

/* Five digits of a time in steps of 1/60 s: M:SS.cc, at most 9:59.99. */
static void time_digits(P2eWorld *w, uint32_t first, uint32_t steps)
{
    uint32_t cs = (steps * 5u + 1u) / 3u;
    if (cs > 59999u) cs = 59999u;
    set(w, first, (int32_t)(cs / 6000u));
    set(w, first + 1u, (int32_t)(cs / 1000u % 6u));
    set(w, first + 2u, (int32_t)(cs / 100u % 10u));
    set(w, first + 3u, (int32_t)(cs / 10u % 10u));
    set(w, first + 4u, (int32_t)(cs % 10u));
}

/* --- The director ---------------------------------------------------------- */

typedef struct Director {
    int32_t state, clock, chosen, laps_seen, unsaved, flash;
} Director;

static Director *director(P2eScript *self) { return (Director *)self->state.i; }

static void control(P2eWorld *w, int on)
{
    int n;
    for (n = 0; n < CARS; n++) p2e_vehicle_control(w, numbered(w, "car", n, ""), on);
}

static void flash(P2eWorld *w, Director *d, const char *tag)
{
    show(w, "flash-best", 0);
    show(w, "flash-final", 0);
    show(w, tag, 1);
    d->flash = 120;
}

static void leave(P2eWorld *w, Director *d, int screen)
{
    if (d->unsaved) p2e_request_save(w, 0);
    d->unsaved = 0;
    set(w, V_SCREEN, screen);
    p2e_load_scene(w, P2E_NONE);
}

static void start_countdown(P2eWorld *w, Director *d)
{
    d->state = STATE_COUNTDOWN;
    d->clock = 0;
    show(w, "menu", 0);
    show(w, "menu-best", 0);
    show(w, "menu-none", 0);
    show(w, "hud", 1);
    show(w, "hint", 1);
    p2e_set_camera(w, P2E_NONE); /* the chase camera */
}

static void best_text(P2eWorld *w, int in_menu)
{
    const uint32_t best = (uint32_t)var(w, V_BEST);
    time_digits(w, V_BEST_TEXT, best);
    show(w, "best-none", !in_menu && !best);
    show(w, "best-time", !in_menu && best);
    show(w, "menu-best", in_menu && best);
    show(w, "menu-none", in_menu && !best);
}

static void director_start(P2eWorld *w, P2eScript *self)
{
    Director *d = director(self);
    const int screen = var(w, V_SCREEN);
    set(w, V_SCREEN, 0);
    /* A changed track has its own best lap. */
    if (var(w, V_TRACK) != (int32_t)self->param[0]) {
        set(w, V_TRACK, (int32_t)self->param[0]);
        set(w, V_BEST, 0);
    }
    set(w, V_CARS, CARS);
    set(w, V_LAPS, (int32_t)p2e_race_laps(w));
    control(w, 0);
    if (!var(w, V_BOOTED)) {
        set(w, V_BOOTED, 1);
        p2e_request_load(w, 0); /* works once there is a save: the scene starts again with it */
    }
    if (screen) {
        start_countdown(w, d);
        best_text(w, 0);
    } else {
        d->state = STATE_MENU;
        show(w, "menu", 1);
        best_text(w, 1);
    }
}

static void results_update(P2eWorld *w, Director *d)
{
    int n;
    for (n = 0; n < CARS; n++) {
        const P2eVehicleState *s = p2e_vehicle(w, numbered(w, "car", n, ""));
        const uint32_t name = numbered(w, "car", n, "-name"), time = numbered(w, "car", n, "-time"),
                       racing = numbered(w, "car", n, "-racing");
        const uint32_t row[3] = {name, time, racing};
        float y;
        int k;
        if (!s) continue;
        y = ROW_Y + ROW_STEP * (float)(s->place ? s->place - 1u : (uint32_t)n);
        show_entity(w, name, 1);
        show_entity(w, time, s->finish_steps != 0);
        show_entity(w, racing, s->finish_steps == 0);
        for (k = 0; k < 3; k++) {
            float *at = row[k] == P2E_NONE ? 0 : p2e_position(w, row[k]);
            if (at) at[1] = y;
        }
        if (s->finish_steps) time_digits(w, (uint32_t)(V_RESULT + 5 * n), s->finish_steps);
    }
    (void)d;
}

static void finish(P2eWorld *w, Director *d, uint32_t place)
{
    const uint32_t player = numbered(w, "car", 0, "");
    d->state = STATE_RESULTS;
    d->clock = 0;
    d->chosen = 0;
    p2e_vehicle_control(w, player, 0);
    show(w, "hud", 0);
    show(w, "best-none", 0);
    show(w, "best-time", 0);
    show(w, "wrong-way", 0);
    show(w, "flash-best", 0);
    show(w, "flash-final", 0);
    show(w, "go", 0);
    show(w, "results", 1);
    show(w, "results-mark", 1);
    show(w, place == 1u ? "result-win" : "result-lose", 1);
    sound(w, place == 1u ? "snd-win" : "snd-lose");
    results_update(w, d);
    if (d->unsaved) p2e_request_save(w, 0);
    d->unsaved = 0;
}

/* Up and down choose, CROSS or START takes. The editor's keyboard drives with
 * the arrows too, so a press that also moves does not take. */
static int menu(P2eWorld *w, Director *d, int items)
{
    const uint32_t pressed = p2e_pressed(w), held = p2e_input(w)->buttons;
    if (items > 1 && (pressed & (P2E_PAD_UP | P2E_PAD_DOWN))) {
        d->chosen = (d->chosen + ((pressed & P2E_PAD_DOWN) ? 1 : items - 1)) % items;
        sound(w, "snd-move");
    }
    if (pressed & P2E_PAD_START) return d->chosen;
    if ((pressed & P2E_PAD_CROSS) && !(held & (P2E_PAD_UP | P2E_PAD_DOWN))) return d->chosen;
    return -1;
}

static void director_update(P2eWorld *w, P2eScript *self, float dt)
{
    Director *d = director(self);
    const P2eVehicleState *player = p2e_vehicle(w, numbered(w, "car", 0, ""));
    (void)dt;
    if (!player) return;
    set(w, V_STATE, d->state);

    if (d->state == STATE_MENU) {
        p2e_set_camera(w, tagged(w, "overview"));
        if (menu(w, d, 1) >= 0) {
            sound(w, "snd-go");
            start_countdown(w, d);
            best_text(w, 0);
        }
        return;
    }
    if (d->state == STATE_RESULTS) {
        int taken;
        float *mark = p2e_position(w, tagged(w, "results-mark"));
        d->clock++;
        results_update(w, d);
        taken = d->clock > MENU_WAIT ? menu(w, d, 2) : -1;
        if (mark) mark[1] = ROW_Y + ROW_STEP * 5.0f + ROW_STEP * (float)d->chosen;
        if (taken >= 0) leave(w, d, taken == 0 ? 1 : 0);
        return;
    }
    if (p2e_pressed(w) & P2E_PAD_SELECT) {
        leave(w, d, 0);
        return;
    }
    if (d->state == STATE_COUNTDOWN) {
        const int t = d->clock++;
        if (t == 30 || t == 90 || t == 150) {
            set(w, V_COUNT, t == 30 ? 3 : t == 90 ? 2 : 1);
            show(w, "count", 1);
            sound(w, "snd-beep");
        }
        if (t >= STEP_GO) {
            d->state = STATE_RACE;
            d->clock = 0;
            d->laps_seen = 0;
            control(w, 1);
            show(w, "count", 0);
            show(w, "go", 1);
            sound(w, "snd-go");
        }
    } else {
        if (d->clock == GO_SHOWN) {
            show(w, "go", 0);
            show(w, "hint", 0);
        }
        d->clock++;
    }

    if ((int32_t)player->lap > d->laps_seen) {
        const uint32_t lap = player->last_lap_steps;
        const int record = !var(w, V_BEST) || lap < (uint32_t)var(w, V_BEST);
        d->laps_seen = (int32_t)player->lap;
        if (record) {
            set(w, V_BEST, (int32_t)lap);
            d->unsaved = 1;
            best_text(w, 0);
        }
        if (!player->finish_steps) {
            sound(w, "snd-lap");
            if (player->lap + 1u == p2e_race_laps(w)) flash(w, d, "flash-final");
            else if (record) flash(w, d, "flash-best");
        }
    }
    if (player->finish_steps) {
        finish(w, d, player->place);
        return;
    }
    if (d->flash && !--d->flash) {
        show(w, "flash-best", 0);
        show(w, "flash-final", 0);
    }
    set(w, V_LAP, (int32_t)(player->lap + 1u < p2e_race_laps(w) ? player->lap + 1u : p2e_race_laps(w)));
    set(w, V_PLACE, (int32_t)player->place);
    time_digits(w, V_TIME, player->lap_steps);
    show(w, "wrong-way", player->wrong_way && d->state == STATE_RACE);
}

/* --- A car: engine, dust, skid marks and knocks ---------------------------- */

typedef struct Car {
    uint32_t loop, dust;
    float speed;
    int32_t dusting, marks, stall, recovery;
} Car;

static Car *car_of(P2eScript *self) { return (Car *)self->state.i; }

static void car_start(P2eWorld *w, P2eScript *self)
{
    Car *c = car_of(self);
    const int n = (int)self->param[0];
    float at[3];
    p2e_world_position(w, self->entity, at);
    c->loop = n == 0 ? p2e_loop_sound(w, self->ref, 0.2f, 0.0f, 220)
                     : p2e_loop_sound_at(w, self->ref, at, 45.0f, 100);
    c->dust = numbered(w, "car", n, "-dust");
}

/* A mark on the road under one rear wheel; the oldest of the pool goes first.
 * The next mark's number is kept by the first pool entry's script. */
static void mark(P2eWorld *w, float x, float y, float z, float yaw)
{
    static const float up[3] = {0.0f, 1.0f, 0.0f};
    const uint32_t tag = p2e_hash("skid");
    uint32_t e = p2e_spawn(w, tag);
    const float point[3] = {x, y, z};
    if (e == P2E_NONE) { /* all in use: move the one that has been down longest */
        uint32_t n = (uint32_t)var(w, V_RESULT + 5 * CARS) % SKIDS, i;
        e = p2e_find(w, tag, P2E_NONE);
        for (i = 0; i < n && e != P2E_NONE; i++) e = p2e_find(w, tag, e);
        set(w, V_RESULT + 5 * CARS, (int32_t)((n + 1u) % SKIDS));
        if (e == P2E_NONE) return;
    }
    if (p2e_place_on_surface(w, e, point, up, 0.04f)) p2e_rotate(w, e, 2, yaw);
}

/* Whether another car is near enough to have been the thing hit. */
static int beside_a_car(const P2eWorld *w, const P2eVehicleState *s)
{
    int n;
    for (n = 0; n < CARS; n++) {
        const P2eVehicleState *o = p2e_vehicle(w, numbered(w, "car", n, ""));
        float x, z;
        if (!o || o == s) continue;
        x = o->position[0] - s->position[0];
        z = o->position[2] - s->position[2];
        if (x * x + z * z < 2.6f * 2.6f) return 1;
    }
    return 0;
}

static void car_update(P2eWorld *w, P2eScript *self, float dt)
{
    Car *c = car_of(self);
    const P2eVehicleState *s = p2e_vehicle(w, self->entity);
    const int n = (int)self->param[0];
    float speed, fx, fz, side, pitch;
    int sliding;
    (void)dt;
    if (!s) return;
    speed = p2e_vehicle_speed(w, self->entity);
    fx = -sinf(s->yaw);
    fz = -cosf(s->yaw);
    side = s->velocity[0] * -fz + s->velocity[2] * fx;
    pitch = 0.6f + 1.3f * fabsf(speed) / 30.0f + (s->throttle > 0.0f && s->control ? 0.08f : 0.0f);
    p2e_loop_set_pitch(w, c->loop, pitch > 2.0f ? 2.0f : pitch);
    if (n == 0) p2e_loop_set_level(w, c->loop, s->control && s->throttle > 0.0f ? 0.32f : 0.18f, 0.0f);
    else p2e_loop_set_position(w, c->loop, s->position);

    sliding = s->grounded && fabsf(speed) > 8.0f && (fabsf(side) > SKID_SIDE || (s->control && s->handbrake));
    if (c->dust != P2E_NONE && sliding != c->dusting) {
        p2e_emission(w, c->dust, sliding);
        c->dusting = sliding;
    }
    if (sliding && ++c->marks >= 3) {
        const float back = 1.1f, out = 0.72f, ground = s->position[1] - 0.92f;
        const float x = s->position[0] - fx * back, z = s->position[2] - fz * back;
        c->marks = 0;
        mark(w, x - fz * out, ground, z + fx * out, s->yaw);
        mark(w, x + fz * out, ground, z - fx * out, s->yaw);
    }

    /* A knock: much speed gone in one step, and not to a brake or another car. */
    if (c->recovery) c->recovery--;
    if (c->stall) {
        if (!--c->stall && var(w, V_STATE) == STATE_RACE && !s->finish_steps) p2e_vehicle_control(w, self->entity, 1);
    } else if (!c->recovery && s->control && !s->finish_steps && s->brake == 0.0f && fabsf(c->speed) - fabsf(speed) > KNOCK_SPEED &&
               !beside_a_car(w, s)) {
        p2e_vehicle_control(w, self->entity, 0);
        c->stall = STALL;
        c->recovery = STALL + RECOVERY;
        if (n == 0) sound(w, "snd-knock"); /* only the player's is heard */
    }
    c->speed = speed;
}

/* A sound the director asks for by sending "play". */
static void player_event(P2eWorld *w, P2eScript *self, const P2eEvent *e)
{
    if (e->name == p2e_hash("play")) p2e_play_sound(w, self->ref);
}

/* --- The network's view (p2e/netrace.h) ------------------------------------ */

/* A client of a networked race runs only this: the server drives the cars and decides the
 * race. The client's code puts the lifecycle in these variables and the cars' states in the
 * world, and this shows them: the screens of each state, the camera behind one's own car, the
 * results. Keep the numbers with P2E_NETRACE_VAR_*. */
enum { V_NET_STATE = 48, V_NET_SECONDS, V_NET_SLOT, V_NET_CARS, V_NET_SEATED, V_NET_READY, V_NET_FINISHED, V_NET_SEATS };
enum { NET_WAITING, NET_READY, NET_COUNTDOWN, NET_PLAYING, NET_RESULTS };
#define NET_GO_SHOWN 60

typedef struct NetView {
    int32_t state, go;
} NetView;

static NetView *net_view(P2eScript *self) { return (NetView *)self->state.i; }

static void netdirector_start(P2eWorld *w, P2eScript *self)
{
    NetView *d = net_view(self);
    d->state = -1;
    d->go = 0;
    set(w, V_LAPS, (int32_t)p2e_race_laps(w));
    show(w, "hud", 0);
}

static void net_results(P2eWorld *w, int cars, int seats, int slot)
{
    int n;
    uint32_t own_place = 0;
    for (n = 0; n < 4; n++) {
        const char *place[4] = {"place1", "place2", "place3", "place4"};
        show(w, place[n], n < cars);
    }
    for (n = 0; n < 4; n++) {
        const P2eVehicleState *s = n < cars ? p2e_vehicle(w, numbered(w, "car", n, "")) : 0;
        const uint32_t name = numbered(w, "car", n, "-name"), ai = numbered(w, "car", n, "-ai"),
                       time = numbered(w, "car", n, "-time"), racing = numbered(w, "car", n, "-racing"),
                       me = numbered(w, "car", n, "-me");
        const uint32_t row[5] = {name, ai, time, racing, me};
        const int computer = n >= seats;
        float y;
        int k;
        show_entity(w, name, s && !computer);
        show_entity(w, ai, s && computer);
        show_entity(w, time, s && s->finish_steps != 0);
        show_entity(w, racing, s && s->finish_steps == 0);
        show_entity(w, me, s && n == slot);
        if (!s) continue;
        y = ROW_Y + ROW_STEP * (float)(s->place ? s->place - 1u : (uint32_t)n);
        for (k = 0; k < 5; k++) {
            float *at = row[k] == P2E_NONE ? 0 : p2e_position(w, row[k]);
            if (at) at[1] = y;
        }
        if (s->finish_steps) time_digits(w, (uint32_t)(V_RESULT + 5 * n), s->finish_steps);
        if (n == slot) own_place = s->finish_steps ? s->place : 0u;
    }
    show(w, "result-win", own_place == 1u);
    show(w, "result-lose", own_place != 1u);
}

static void netdirector_update(P2eWorld *w, P2eScript *self, float dt)
{
    NetView *d = net_view(self);
    const int state = var(w, V_NET_STATE), slot = var(w, V_NET_SLOT), cars = var(w, V_NET_CARS),
              seats = var(w, V_NET_SEATS);
    const uint32_t entity = numbered(w, "car", slot, "");
    const P2eVehicleState *own = cars > slot && entity != P2E_NONE ? p2e_vehicle(w, entity) : 0;
    const int has_car = own && p2e_enabled(w, entity);
    const int racing = state == NET_PLAYING, count = state == NET_COUNTDOWN, results = state == NET_RESULTS;
    (void)dt;
    p2e_set_camera(w, has_car ? numbered(w, "chase", slot, "") : tagged(w, "overview"));
    if (d->state == NET_COUNTDOWN && state == NET_PLAYING) d->go = NET_GO_SHOWN;
    d->state = state;
    if (d->go > 0) d->go--;

    show(w, "hud", has_car && (racing || count));
    show(w, "count", has_car && count);
    show(w, "go", d->go > 0);
    show(w, "wrong-way", has_car && racing && own->wrong_way);
    set(w, V_COUNT, var(w, V_NET_SECONDS));
    if (has_car) {
        const uint32_t laps = p2e_race_laps(w);
        set(w, V_LAP, (int32_t)(own->lap + 1u < laps ? own->lap + 1u : laps));
        set(w, V_LAPS, (int32_t)laps);
        set(w, V_PLACE, (int32_t)(own->place ? own->place : (uint32_t)slot + 1u));
        set(w, V_CARS, cars);
        time_digits(w, V_TIME, own->finish_steps ? own->finish_steps : own->race_steps);
    }

    show(w, "net-waiting", state == NET_WAITING);
    show(w, "net-ready", state == NET_READY);
    show(w, "net-counting", count);
    show(w, "net-racing", racing && d->go == 0 && has_car && !own->finish_steps);
    show(w, "net-next", results);
    show(w, "net-watching", racing && !has_car);
    show(w, "net-line", state != NET_PLAYING || !has_car || own->finish_steps != 0 || d->go == 0);
    show(w, "results", results);
    if (results) net_results(w, cars, seats, slot);
    else {
        int n;
        for (n = 0; n < 4; n++) {
            const char *place[4] = {"place1", "place2", "place3", "place4"};
            show(w, place[n], 0);
        }
        show(w, "result-win", 0);
        show(w, "result-lose", 0);
        for (n = 0; n < 4; n++) {
            show_entity(w, numbered(w, "car", n, "-name"), 0);
            show_entity(w, numbered(w, "car", n, "-ai"), 0);
            show_entity(w, numbered(w, "car", n, "-time"), 0);
            show_entity(w, numbered(w, "car", n, "-racing"), 0);
            show_entity(w, numbered(w, "car", n, "-me"), 0);
        }
    }
}

/* "skid" does nothing: an entity with a script is one the cooker expects to
 * move, so that the marks are drawn wherever they are put. */
P2E_REGISTER({.name = "director", .start = director_start, .update = director_update},
             {.name = "netdirector", .start = netdirector_start, .update = netdirector_update, .view = 1},
             {.name = "car", .start = car_start, .update = car_update},
             {.name = "sound", .event = player_event},
             {.name = "skid"});
