#include "p2e/netrace.h"
#include "netgame_internal.h"

#include <math.h>
#include <string.h>

#define PI 3.14159265f
#define DT (1.0f / 60.0f)
#define LINGER_TICKS 180u /* a finished car stays this long, then leaves the track */
#define JUMP_METRES 3.0f  /* one tick moves a car 0.5 m; this far is a put back */
/* A correction below this many metres is none. */
#define NOTHING 0.01f

static const char *const tags[P2E_NETRACE_CARS] = {"car0", "car1", "car2", "car3"};
static const char *const computer_names[P2E_NETRACE_CARS] = {"YOU", "MARA", "OTTO", "PIP"};

P2E_STATIC_ASSERT(netrace_vars, P2E_NETRACE_VAR_SEATS < P2E_VARS);

uint64_t p2e_netrace_fingerprint(const P2ePak *pak)
{
    static const char profile[] = "MERCURY-RACE-1";
    uint64_t hash = UINT64_C(14695981039346656037);
    unsigned i;
    for (i = 0; i < sizeof profile - 1u; ++i) hash = (hash ^ (uint8_t)profile[i]) * UINT64_C(1099511628211);
    for (i = 0; i < 8; ++i)
        hash = (hash ^ (uint8_t)(pak->header->content_hash >> (8 * i))) * UINT64_C(1099511628211);
    return hash;
}

const char *p2e_netrace_car_name(unsigned car, int computer)
{
    static const char *const people[P2E_NETRACE_CARS] = {"P1", "P2", "P3", "P4"};
    if (car >= P2E_NETRACE_CARS) return "";
    return computer ? computer_names[car] : people[car];
}

/* --- Scenes ---------------------------------------------------------------- */

static const void *section(const P2eSceneHeader *s, int which) { return (const uint8_t *)s + s->section[which].offset; }

/* A scene of a networked race: a track, at least two vehicles, all driven by a script. */
static int race_scene(const P2ePak *pak, uint32_t entry)
{
    const P2eSceneHeader *s;
    const P2eVehicle *vehicles;
    uint32_t i;
    if (entry >= pak->header->asset_count || pak->entries[entry].type != P2E_ASSET_SCENE) return 0;
    s = (const P2eSceneHeader *)p2e_pak_blob(pak, entry);
    if (!s || s->section[P2E_SEC_VEHICLE].count < 2u || s->section[P2E_SEC_TRACK_POINT].count < 3u) return 0;
    vehicles = (const P2eVehicle *)section(s, P2E_SEC_VEHICLE);
    for (i = 0; i < s->section[P2E_SEC_VEHICLE].count; ++i)
        if (vehicles[i].driver != P2E_DRIVER_SCRIPT) return 0;
    return 1;
}

uint32_t p2e_netrace_scene(const P2ePak *pak, uint32_t number)
{
    uint32_t i, seen = 0;
    if (!pak || !number) return P2E_NONE;
    for (i = 0; i < pak->header->asset_count; ++i)
        if (race_scene(pak, i) && ++seen == number) return i;
    return P2E_NONE;
}

/* --- Shared ---------------------------------------------------------------- */

void p2e_netrace_controls(const P2eInput *input, P2eNetRaceControls *controls)
{
    float steer = input->left_x;
    if (!(steer == steer)) steer = 0.0f;
    steer = steer > 1.0f ? 1.0f : steer < -1.0f ? -1.0f : steer;
    if (input->buttons & P2E_PAD_LEFT) steer = -1.0f;
    if (input->buttons & P2E_PAD_RIGHT) steer = 1.0f;
    controls->steer = steer;
    controls->throttle = (input->buttons & P2E_PAD_CROSS) ? 1.0f : 0.0f;
    controls->brake = (input->buttons & P2E_PAD_SQUARE) ? 1.0f : 0.0f;
    controls->handbrake = (input->buttons & P2E_PAD_CIRCLE) ? 1 : 0;
}

static float held_coordinate(float value)
{
    if (value != value) return 0.0f;
    return value > P2E_NET_COORDINATE_MAX ? P2E_NET_COORDINATE_MAX
           : value < -P2E_NET_COORDINATE_MAX ? -P2E_NET_COORDINATE_MAX : value;
}

static int16_t unit(float component)
{
    float scaled = floorf(component * 32767.0f + 0.5f);
    if (scaled != scaled) return 0;
    return (int16_t)(scaled > 32767.0f ? 32767.0f : scaled < -32767.0f ? -32767.0f : scaled);
}

static float heading(float yaw)
{
    if (yaw != yaw) return 0.0f;
    while (yaw > PI) yaw -= 2.0f * PI;
    while (yaw < -PI) yaw += 2.0f * PI;
    return yaw;
}

static uint8_t cap8(uint32_t value) { return (uint8_t)(value > 255u ? 255u : value); }

/* The wire's car of a vehicle state. */
static void car_of(P2eNetRaceCar *c, const P2eVehicleState *s, unsigned flags, uint8_t serial)
{
    unsigned k;
    for (k = 0; k < 3; ++k) {
        c->position[k] = held_coordinate(s->position[k]);
        c->velocity[k] = held_coordinate(s->velocity[k]);
        c->up[k] = unit(s->up[k]);
    }
    c->yaw = heading(s->yaw);
    c->lap = cap8(s->lap);
    c->checkpoint = (uint8_t)(s->checkpoint > 32u ? 32u : s->checkpoint);
    c->place = (uint8_t)(s->place > P2E_NETRACE_CARS ? P2E_NETRACE_CARS : s->place);
    c->flags = (uint8_t)(flags | (s->grounded ? P2E_NET_CAR_GROUNDED : 0u) | (s->control ? P2E_NET_CAR_CONTROL : 0u) |
                         (s->wrong_way ? P2E_NET_CAR_WRONG_WAY : 0u));
    c->serial = serial;
    c->finish_steps = s->finish_steps;
    c->race_steps = s->race_steps;
}

/* The vehicle state of a wire car, over `s` (which keeps what the wire does not carry). */
static void state_of(P2eVehicleState *s, const P2eNetRaceCar *c)
{
    unsigned k;
    float length;
    for (k = 0; k < 3; ++k) {
        s->position[k] = c->position[k];
        s->velocity[k] = c->velocity[k];
        s->up[k] = (float)c->up[k] / 32767.0f;
    }
    length = sqrtf(s->up[0] * s->up[0] + s->up[1] * s->up[1] + s->up[2] * s->up[2]);
    for (k = 0; k < 3; ++k) s->up[k] = length > 0.0f ? s->up[k] / length : (float)(k == 1);
    s->yaw = c->yaw;
    s->grounded = (c->flags & P2E_NET_CAR_GROUNDED) != 0;
    s->control = (c->flags & P2E_NET_CAR_CONTROL) != 0;
    s->wrong_way = (c->flags & P2E_NET_CAR_WRONG_WAY) != 0;
    s->lap = c->lap;
    s->checkpoint = c->checkpoint;
    s->place = c->place;
    s->finish_steps = c->finish_steps;
    s->race_steps = c->race_steps;
}

/* --- Server ---------------------------------------------------------------- */

static P2eResult enter(P2eNetRaceServer *server, uint32_t scene)
{
    P2eWorld *w = &server->world;
    P2eResult result = p2e_world_init(w, server->pak, scene, server->arena, server->arena_size);
    unsigned n;
    if (result != P2E_OK) return result;
    server->unbound_scripts = p2e_world_bind(w, NULL, 0, &server->game);
    w->script_roles = P2E_SCRIPTS_RULES;
    if (!race_scene(server->pak, scene) || !p2e_race_laps(w)) return P2E_ERR_FORMAT;
    for (n = 0; n < server->cars; ++n) {
        const uint32_t e = p2e_find(w, p2e_hash(tags[n]), P2E_NONE);
        const P2eVehicleState *s = e == P2E_NONE ? NULL : p2e_vehicle(w, e);
        if (!s || !p2e_vehicle_drive(w, e, 0.0f, 0.0f, 0.0f, 0)) return P2E_ERR_FORMAT;
        server->entity[n] = e;
        p2e_vehicle_control(w, e, 0); /* held on the grid */
        memcpy(server->last[n], s->position, sizeof server->last[n]);
        ++server->serial[n];
        server->out[n] = 0;
    }
    /* A scene with more cars than the race has leaves them out. */
    for (n = server->cars; n < P2E_NETRACE_CARS; ++n) {
        const uint32_t e = p2e_find(w, p2e_hash(tags[n]), P2E_NONE);
        if (e != P2E_NONE) p2e_despawn(w, e);
    }
    memset(server->racing, 0, sizeof server->racing);
    memset(server->done, 0, sizeof server->done);
    server->first_finish = 0;
    return P2E_OK;
}

static P2eResult load_map(P2eNetRaceServer *server, uint32_t scene)
{
    const P2eResult result = enter(server, scene);
    if (result == P2E_OK) ++server->loads;
    return result;
}

P2eResult p2e_netrace_server_init(P2eNetRaceServer *server, const P2eNetRaceConfig *config)
{
    uint32_t i;
    if (!server || !config || !config->pak || !config->match || !config->rotation) return P2E_ERR_FORMAT;
    if (!config->players || config->players > P2E_NETRACE_CARS || config->ai > P2E_NETRACE_CARS - 1u ||
        config->players + config->ai > P2E_NETRACE_CARS ||
        config->grace_ticks > P2E_NETMATCH_MAX_TICKS)
        return P2E_ERR_LIMIT;
    memset(server, 0, sizeof *server);
    server->pak = config->pak;
    server->arena = config->arena;
    server->arena_size = config->arena_size;
    server->players = config->players;
    server->ai = config->ai;
    server->cars = config->players + config->ai;
    server->grace_ticks = config->grace_ticks ? config->grace_ticks : P2E_NETRACE_FINISH_GRACE_TICKS;
    {
        P2eNetMatchConfig match = *config->match;
        if (match.seats != config->players || !p2e_netmatch_init(&server->match, &match)) return P2E_ERR_LIMIT;
    }
    for (i = 0; i < server->match.config.maps; ++i) {
        /* Every map must be a race scene of this PAK, and it must enter. */
        server->rotation[i] = config->rotation[i];
        if (!race_scene(config->pak, config->rotation[i])) return P2E_ERR_FORMAT;
        server->status = enter(server, config->rotation[i]);
        if (server->status != P2E_OK) return server->status;
    }
    server->loads = 0;
    server->status = load_map(server, server->rotation[0]);
    return server->status;
}

void p2e_netrace_server_slot(P2eNetRaceServer *server, unsigned slot, uint32_t session)
{
    if (server && slot < server->players) p2e_netgame_slot_session(&server->slots[slot], session);
}

void p2e_netrace_server_input(P2eNetRaceServer *server, unsigned slot, const P2eNetInput *input)
{
    if (!server || !input || slot >= server->players) return;
    p2e_netgame_slot_input(&server->slots[slot], server->tick, input);
}

static int finished(const P2eNetRaceServer *server, unsigned n)
{
    const P2eVehicleState *s = p2e_vehicle(&server->world, server->entity[n]);
    return s && s->finish_steps != 0;
}

/* The car leaves the race: no control, and off the track. */
static void remove_car(P2eNetRaceServer *server, unsigned n)
{
    p2e_vehicle_control(&server->world, server->entity[n], 0);
    p2e_despawn(&server->world, server->entity[n]);
}

/* A seat that nobody holds has no car in the race. */
static void begin(P2eNetRaceServer *server)
{
    unsigned n;
    for (n = 0; n < server->cars; ++n) {
        if (n < server->players && !server->slots[n].session) {
            server->out[n] = 1;
            remove_car(server, n);
            continue;
        }
        server->racing[n] = 1;
        p2e_vehicle_control(&server->world, server->entity[n], 1);
    }
}

/* One tick of the world with the commands of the seats that hold a session. */
static void step_world(P2eNetRaceServer *server)
{
    P2eWorld *w = &server->world;
    P2eInput alone = {0};
    unsigned n;
    for (n = 0; n < server->cars; ++n) {
        const uint32_t e = server->entity[n];
        const P2eVehicleState *s = p2e_vehicle(w, e);
        if (server->out[n] || !s) continue;
        if (n >= server->players) {
            if (s->control) p2e_vehicle_autodrive(w, e);
        } else if (!server->slots[n].session) {
            /* The seat was freed (its player was silent for the rejoin time): its car is out. */
            if (!s->finish_steps) server->out[n] = 1;
            remove_car(server, n);
        } else {
            P2eInput input;
            P2eNetRaceControls c = {0};
            p2e_netgame_slot_command(&server->slots[n], server->tick, &input);
            p2e_netrace_controls(&input, &c);
            p2e_vehicle_drive(w, e, c.throttle, c.brake, c.steer, c.handbrake);
        }
    }
    p2e_world_update(w, DT, &alone);
    w->sound_count = 0;
    for (n = 0; n < server->cars; ++n) {
        const P2eVehicleState *s = p2e_vehicle(w, server->entity[n]);
        float moved[3];
        unsigned k;
        if (!s || server->out[n]) continue;
        for (k = 0; k < 3; ++k) moved[k] = s->position[k] - server->last[n][k];
        if (moved[0] * moved[0] + moved[1] * moved[1] + moved[2] * moved[2] > JUMP_METRES * JUMP_METRES) {
            ++server->serial[n]; /* put back on the track, or fell out of the level */
            ++server->put_backs;
        }
        memcpy(server->last[n], s->position, sizeof server->last[n]);
        if (s->finish_steps) {
            /* The line was crossed. Every car stops there and leaves the track a moment later. */
            if (!server->first_finish) server->first_finish = server->tick + 1u;
            if (!server->done[n]) server->done[n] = server->tick + 1u;
            if (s->control) p2e_vehicle_control(w, server->entity[n], 0);
            if (server->tick + 1u - server->done[n] >= LINGER_TICKS && p2e_enabled(w, server->entity[n]))
                remove_car(server, n);
        }
    }
}

/* Whether the race is over by its own rules: the first car home started a clock,
 * and it ends when every person still racing is home or the time is up. */
static int race_over(const P2eNetRaceServer *server)
{
    unsigned n, waiting = 0;
    if (!server->first_finish) return 0;
    if (server->tick - server->first_finish >= server->grace_ticks) return 1;
    for (n = 0; n < server->players; ++n)
        if (server->racing[n] && !server->out[n] && !finished(server, n)) ++waiting;
    return waiting == 0;
}

/* The order is final: a result for the log, and every car stopped. */
static void finish(P2eNetRaceServer *server, int timed_out)
{
    P2eNetRaceResult *r = &server->result;
    unsigned n;
    memset(r, 0, sizeof *r);
    r->number = server->match.number;
    r->map = server->match.map;
    r->scene_entry = server->world.scene_entry;
    r->ticks = server->tick - server->began_tick;
    r->cars = (uint8_t)server->cars;
    r->timed_out = (uint8_t)timed_out;
    r->seated = server->match.seated;
    for (n = 0; n < server->cars; ++n) {
        const P2eVehicleState *s = p2e_vehicle(&server->world, server->entity[n]);
        P2eNetRaceResultCar *c = &r->car[n];
        if (!s) continue;
        c->place = (uint8_t)s->place;
        c->finished = s->finish_steps != 0;
        c->computer = n >= server->players;
        c->out = (uint8_t)(server->out[n] && !c->finished);
        c->laps = cap8(s->lap);
        c->finish_steps = s->finish_steps;
        p2e_vehicle_control(&server->world, server->entity[n], 0);
    }
    ++server->results;
}

/* The lifecycle's tick: the machine decides, then the world follows. */
static P2eResult step_lifecycle(P2eNetRaceServer *server)
{
    unsigned seated = 0, ready = 0, events, n;
    P2eResult result = P2E_OK;
    for (n = 0; n < server->players; ++n)
        if (server->slots[n].session) seated |= 1u << n;
    if (server->match.state != P2E_NETMATCH_PLAYING) {
        /* The commands are taken as in play, so that the queue moves on: the
         * only thing read of them is the ready button. */
        for (n = 0; n < server->players; ++n) {
            P2eInput held;
            if (!(seated & (1u << n))) continue;
            p2e_netgame_slot_command(&server->slots[n], server->tick, &held);
            if (held.buttons & (P2E_PAD_START | P2E_PAD_CROSS)) ready |= 1u << n;
        }
    }
    events = p2e_netmatch_tick(&server->match, seated, ready,
                               server->match.state == P2E_NETMATCH_PLAYING && race_over(server));
    if (events & P2E_NETMATCH_LOAD_MAP) result = load_map(server, server->rotation[server->match.map]);
    if (result == P2E_OK && (events & P2E_NETMATCH_BEGIN)) {
        server->began_tick = server->tick;
        begin(server);
    }
    if (events & P2E_NETMATCH_FINISH) finish(server, (events & P2E_NETMATCH_TIME_UP) != 0);
    if (result == P2E_OK && server->match.state == P2E_NETMATCH_PLAYING && !(events & P2E_NETMATCH_FINISH))
        step_world(server);
    return result;
}

P2eResult p2e_netrace_server_step(P2eNetRaceServer *server)
{
    if (!server) return P2E_ERR_FORMAT;
    if (server->status != P2E_OK) return server->status;
    server->status = step_lifecycle(server);
    if (server->status != P2E_OK) return server->status;
    ++server->tick;
    return server->status;
}

int p2e_netrace_server_snapshot_due(const P2eNetRaceServer *server)
{
    return server && server->status == P2E_OK && server->tick % P2E_NETGAME_SNAPSHOT_TICKS == 0;
}

int p2e_netrace_server_snapshot(const P2eNetRaceServer *server, P2eNetRace *race)
{
    const P2eWorld *w;
    unsigned n;
    if (!server || !race || server->status != P2E_OK) return 0;
    w = &server->world;
    memset(race, 0, sizeof *race);
    race->scene_id = server->pak->entries[w->scene_entry].asset_id;
    race->next_tick = server->tick;
    race->car_count = (uint8_t)server->cars;
    race->laps = (uint8_t)p2e_race_laps(w);
    p2e_netmatch_info(&server->match, &race->match);
    for (n = 0; n < server->cars; ++n) {
        const P2eVehicleState *s = p2e_vehicle(w, server->entity[n]);
        unsigned flags = 0;
        if (!s) continue;
        if (p2e_enabled(w, server->entity[n]) && !server->out[n]) flags |= P2E_NET_CAR_ACTIVE;
        if (n >= server->players) flags |= P2E_NET_CAR_COMPUTER;
        car_of(&race->cars[n], s, flags, server->serial[n]);
    }
    return 1;
}

/* --- Client ---------------------------------------------------------------- */

static void find_cars(P2eNetRaceClient *client, const P2eWorld *w)
{
    unsigned n;
    for (n = 0; n < P2E_NETRACE_CARS; ++n) client->entity[n] = p2e_find(w, p2e_hash(tags[n]), P2E_NONE);
}

static P2eResult bind(P2eNetRaceClient *client, P2eWorld *world)
{
    unsigned n;
    p2e_world_bind(world, client->behaviours, client->behaviour_count, &client->game);
    world->script_roles = P2E_SCRIPTS_VIEW;
    find_cars(client, world);
    for (n = 0; n < P2E_NETRACE_CARS; ++n)
        if (client->entity[n] == P2E_NONE || !p2e_vehicle(world, client->entity[n])) return P2E_ERR_FORMAT;
    return P2E_OK;
}

static void forget_prediction(P2eNetRaceClient *client)
{
    memset(client->history, 0, sizeof client->history);
    memset(client->offset, 0, sizeof client->offset);
    client->yaw_offset = 0.0f;
    client->end = 0;
    client->known = 0;
    client->pilot_live = 0;
}

static void forget_snapshots(P2eNetRaceClient *client)
{
    client->count = client->newest = client->part = 0;
    client->render = client->since = client->held = client->resyncs = 0;
}

P2eResult p2e_netrace_client_init(P2eNetRaceClient *client, P2eWorld *world, const P2ePak *pak, void *arena,
                                  size_t arena_size, const P2eBehaviour *behaviours, uint32_t behaviour_count)
{
    const uint32_t entry = pak ? p2e_netrace_scene(pak, 1) : P2E_NONE;
    P2eResult result;
    if (!client || !world || entry == P2E_NONE) return P2E_ERR_FORMAT;
    result = p2e_world_init(world, pak, entry, arena, arena_size);
    if (result != P2E_OK) return result;
    memset(client, 0, sizeof *client);
    client->behaviours = behaviours;
    client->behaviour_count = behaviour_count;
    client->link.pak = pak;
    client->link.scene_id = pak->entries[entry].asset_id;
    client->want_scene = P2E_NONE;
    return bind(client, world);
}

void p2e_netrace_client_reset(P2eNetRaceClient *client)
{
    const P2ePak *pak;
    if (!client) return;
    pak = client->link.pak;
    {
        const uint64_t scene = client->link.scene_id;
        memset(&client->link, 0, sizeof client->link);
        client->link.scene_id = scene;
    }
    client->link.pak = pak;
    client->want_scene = P2E_NONE;
    client->have_waiting = 0;
    memset(&client->match, 0, sizeof client->match);
    forget_prediction(client);
    forget_snapshots(client);
}

void p2e_netrace_client_slot(P2eNetRaceClient *client, P2eWorld *world, unsigned slot)
{
    (void)world;
    if (client && slot < P2E_NETRACE_CARS) client->slot = (uint8_t)slot;
}

static const P2eNetRace *at(const P2eNetRaceClient *c, unsigned back)
{
    return &c->ring[(c->newest + P2E_NETRACE_SNAPSHOTS - back) % P2E_NETRACE_SNAPSHOTS];
}

static void push(P2eNetRaceClient *c, const P2eNetRace *race)
{
    if (!c->count) c->render = race->next_tick - P2E_NETRACE_DELAY, c->part = 0;
    else c->newest = (uint8_t)((c->newest + 1u) % P2E_NETRACE_SNAPSHOTS);
    c->ring[c->newest] = *race;
    if (c->count < P2E_NETRACE_SNAPSHOTS) ++c->count;
    c->since = 0;
}

/* Once per tick: the render clock follows the newest snapshot by the delay, evenly where
 * the snapshots are uneven, never back and never past it. */
static void advance_clock(P2eNetRaceClient *c)
{
    enum { PARTS = P2E_NETRACE_PARTS, MOST = P2E_NETRACE_PARTS / 4 };
    uint32_t newest;
    int32_t ahead, behind, step;
    if (!c->count) return;
    newest = at(c, 0)->next_tick;
    if (c->since < UINT16_MAX) ++c->since;
    ahead = c->since < P2E_NETRACE_DELAY ? (int32_t)c->since - (int32_t)P2E_NETRACE_DELAY : 0;
    behind = (int32_t)(newest + (uint32_t)ahead - c->render);
    if (behind > P2E_NETRACE_RESYNC || behind < -P2E_NETRACE_RESYNC) {
        c->render = newest + (uint32_t)ahead;
        c->part = 0;
        ++c->resyncs;
        return;
    }
    step = (behind * (int32_t)PARTS - (int32_t)c->part) / 8;
    step = (int32_t)PARTS + (step > (int32_t)MOST ? (int32_t)MOST : step < -(int32_t)MOST ? -(int32_t)MOST : step);
    step += c->part;
    c->render += (uint32_t)(step / (int32_t)PARTS);
    c->part = (uint8_t)(step % (int32_t)PARTS);
    if ((int32_t)(c->render - newest) > 0 || (c->render == newest && c->part)) {
        c->render = newest;
        c->part = 0;
        ++c->held;
    }
}

/* The kept snapshots on either side of the render tick and how far between them it is. */
static int around(const P2eNetRaceClient *c, const P2eNetRace **from, const P2eNetRace **to, float *fraction)
{
    unsigned back;
    if (!c->count) return 0;
    *from = *to = at(c, 0);
    *fraction = 0.0f;
    for (back = 0; back < c->count; ++back) {
        const P2eNetRace *s = at(c, back);
        if ((int32_t)(c->render - s->next_tick) >= 0) {
            *from = s;
            if (back) {
                *fraction = ((float)(c->render - s->next_tick) + (float)c->part / (float)P2E_NETRACE_PARTS) /
                            (float)((*to)->next_tick - s->next_tick);
            } else {
                *to = s;
            }
            return 1;
        }
        *to = s;
    }
    *from = *to; /* older than all that is kept: the oldest */
    return 1;
}

static float mixed(float a, float b, float f) { return a + (b - a) * f; }

static float turned(float from, float to, float f)
{
    float d = to - from;
    if (d > PI) d -= 2.0f * PI;
    if (d < -PI) d += 2.0f * PI;
    return heading(from + d * f);
}

/* A car between two snapshots, or as the first says where the second is not to be trusted. */
static void blend(P2eVehicleState *s, const P2eNetRaceCar *a, const P2eNetRaceCar *b, float f)
{
    unsigned k;
    float apart = 0.0f, length;
    state_of(s, a);
    if (b == a || a->serial != b->serial || !(a->flags & P2E_NET_CAR_ACTIVE) || !(b->flags & P2E_NET_CAR_ACTIVE)) return;
    for (k = 0; k < 3; ++k) apart += (b->position[k] - a->position[k]) * (b->position[k] - a->position[k]);
    if (apart > P2E_NETRACE_JUMP_METRES * P2E_NETRACE_JUMP_METRES) return;
    for (k = 0; k < 3; ++k) {
        s->position[k] = mixed(a->position[k], b->position[k], f);
        s->velocity[k] = mixed(a->velocity[k], b->velocity[k], f);
        s->up[k] = mixed((float)a->up[k], (float)b->up[k], f) / 32767.0f;
    }
    length = sqrtf(s->up[0] * s->up[0] + s->up[1] * s->up[1] + s->up[2] * s->up[2]);
    for (k = 0; k < 3; ++k) s->up[k] = length > 0.0f ? s->up[k] / length : (float)(k == 1);
    s->yaw = turned(a->yaw, b->yaw, f);
}

/* Put the state in the world, and the car in the level or out of it. */
static void show(P2eNetRaceClient *client, P2eWorld *world, unsigned n, const P2eVehicleState *s, int active)
{
    P2eEntity *entity = &world->entities[client->entity[n]];
    entity->flags = (entity->flags & ~P2E_ENTITY_ENABLED) | (active ? P2E_ENTITY_ENABLED : 0u);
    p2e_vehicle_restore(world, s);
    if (active) p2e_vehicle_pose(world, s);
}

/* The variables the views read. */
static void take_vars(P2eNetRaceClient *client, const P2eNetRace *race)
{
    unsigned n, done = 0;
    int32_t *var = client->game.var;
    for (n = 0; n < race->car_count; ++n)
        if (race->cars[n].finish_steps) done |= 1u << n;
    var[P2E_NETRACE_VAR_STATE] = race->match.state;
    var[P2E_NETRACE_VAR_SECONDS] = race->match.seconds;
    var[P2E_NETRACE_VAR_SLOT] = client->slot;
    var[P2E_NETRACE_VAR_CARS] = race->car_count;
    var[P2E_NETRACE_VAR_SEATED] = race->match.seated;
    var[P2E_NETRACE_VAR_READY] = race->match.ready;
    var[P2E_NETRACE_VAR_FINISHED] = (int32_t)done;
    var[P2E_NETRACE_VAR_SEATS] = race->match.seats;
}

static void take_match(P2eNetRaceClient *client, const P2eNetRace *race)
{
    client->match.info = race->match;
    client->match.seats = race->match.seats ? race->match.seats : race->car_count;
    client->match.seen = 1;
    client->cars = race->car_count;
    client->laps = race->laps;
}

/* Whether this client predicts its own car now. */
static int predicting(const P2eNetRaceClient *client)
{
    return client->known && client->match.info.state == P2E_NETMATCH_PLAYING && client->slot < client->cars;
}

static float wrapped(float angle) { return heading(angle); }

/* Draw every car at the render clock; one's own is the prediction. */
static void draw_cars(P2eNetRaceClient *client, P2eWorld *world)
{
    const P2eNetRace *from, *to, *latest;
    float fraction;
    unsigned n;
    if (!around(client, &from, &to, &fraction)) return;
    latest = at(client, 0);
    for (n = 0; n < latest->car_count && n < P2E_NETRACE_CARS; ++n) {
        P2eVehicleState s = *p2e_vehicle(world, client->entity[n]);
        const int active = (latest->cars[n].flags & P2E_NET_CAR_ACTIVE) != 0;
        if (n == client->slot && predicting(client) && active) {
            unsigned k;
            s = client->state;
            for (k = 0; k < 3; ++k) s.position[k] += client->offset[k];
            s.yaw = wrapped(s.yaw + client->yaw_offset);
        } else {
            blend(&s, &from->cars[n], to == from ? &from->cars[n] : &to->cars[n], to == from ? 0.0f : fraction);
        }
        /* The race is the newest snapshot's: the screen must not show last lap's. */
        s.lap = latest->cars[n].lap;
        s.checkpoint = latest->cars[n].checkpoint;
        s.place = latest->cars[n].place;
        s.finish_steps = latest->cars[n].finish_steps;
        s.race_steps = latest->cars[n].race_steps;
        s.wrong_way = (latest->cars[n].flags & P2E_NET_CAR_WRONG_WAY) != 0;
        s.control = (latest->cars[n].flags & P2E_NET_CAR_CONTROL) != 0;
        show(client, world, n, &s, active);
    }
    p2e_world_transforms(world);
}

static float controls_error(const float a[3], const float b[3])
{
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}

/* One command run on the predicted state. */
static void run(P2eNetRaceClient *client, P2eWorld *world, const P2eNetRaceControls *c)
{
    P2eVehicleState *s = &client->state;
    s->throttle = c->throttle;
    s->brake = c->brake;
    s->steer = c->steer;
    s->handbrake = c->handbrake;
    p2e_vehicle_advance(world, s);
}

/* The server's state of the car after all commands before `next_tick`; the commands from
 * there to the one about to be sent run again on top of it. A tick with none gets what the
 * server does with one it has not heard: the last again, and nothing after a while. */
static void reconcile(P2eNetRaceClient *client, P2eWorld *world, const P2eNetRace *race)
{
    const P2eNetRaceCar *car = &race->cars[client->slot];
    P2eNetRaceControls last = {0};
    float before[3], yaw = client->state.yaw;
    uint32_t count = client->link.input_tick - race->next_tick, i;
    unsigned missing = 0;
    int comparable;
    const int active = (car->flags & P2E_NET_CAR_ACTIVE) != 0;
    if (client->slot >= race->car_count || race->match.state != P2E_NETMATCH_PLAYING) {
        client->known = 0; /* nothing is run before the go: the grid is the server's */
        return;
    }
    comparable = client->known && active && client->serial == car->serial;
    memcpy(before, client->state.position, sizeof before);
    if (count >= UINT32_C(0x80000000)) count = 0; /* the server is past the newest command */
    if (count > P2E_NETRACE_REPLAY_MAX) {
        /* Too many unanswered to run again in one frame: drawn from the snapshot like the others. */
        ++client->stats.skipped;
        client->known = 0;
        return;
    }
    client->state = *p2e_vehicle(world, client->entity[client->slot]);
    state_of(&client->state, car);
    client->serial = car->serial;
    client->known = 1;
    if (active) {
        for (i = 0; i < count; ++i) {
            const uint32_t tick = race->next_tick + i, index = tick % P2E_NETRACE_HISTORY;
            if (client->history[index].held && client->history[index].tick == tick) {
                last = client->history[index].controls;
                missing = 0;
            } else if (++missing > P2E_NETGAME_REPEAT_TICKS) {
                memset(&last, 0, sizeof last);
            }
            ++client->stats.replayed;
            run(client, world, &last);
        }
        if (count > client->stats.most_replayed) client->stats.most_replayed = count;
    }
    if (client->end != race->next_tick + count) comparable = 0; /* the clock jumped: other ticks */
    client->end = race->next_tick + count;
    if (!comparable) {
        memset(client->offset, 0, sizeof client->offset);
        client->yaw_offset = 0.0f;
        return;
    }
    {
        float moved[3], error, turn = wrapped(yaw - client->state.yaw);
        unsigned k;
        for (k = 0; k < 3; ++k) moved[k] = before[k] - client->state.position[k];
        error = controls_error(before, client->state.position);
        ++client->stats.reconciled;
        if (error < NOTHING && fabsf(turn) < NOTHING) return;
        ++client->stats.corrected;
        client->stats.error_sum += error;
        if (error > client->stats.error_max) client->stats.error_max = error;
        /* Keep showing what was shown, and let it close on the new one. */
        for (k = 0; k < 3; ++k) client->offset[k] += moved[k];
        client->yaw_offset = wrapped(client->yaw_offset + turn);
        if (controls_error(client->offset, (const float[3]){0.0f, 0.0f, 0.0f}) > P2E_NETRACE_SNAP_METRES ||
            fabsf(client->yaw_offset) > P2E_NETRACE_SNAP_RADIANS) {
            memset(client->offset, 0, sizeof client->offset);
            client->yaw_offset = 0.0f;
            ++client->stats.snapped;
        } else {
            ++client->stats.blended;
        }
    }
}

/* The PAK entry of the scene with this asset ID, or P2E_NONE. */
static uint32_t scene_entry(const P2ePak *pak, uint64_t id)
{
    uint32_t i;
    for (i = 0; i < pak->header->asset_count; ++i)
        if (pak->entries[i].type == P2E_ASSET_SCENE && pak->entries[i].asset_id == id) return i;
    return P2E_NONE;
}

static int apply(P2eNetRaceClient *client, P2eWorld *world, const P2eNetRace *race)
{
    (void)world;
    push(client, race);
    take_match(client, race);
    take_vars(client, race);
    return 1;
}

int p2e_netrace_client_snapshot(P2eNetRaceClient *client, P2eWorld *world, const P2eNetRace *race,
                                const P2eNetWindow *ack)
{
    if (!client || !world || !race || client->link.status != P2E_NETGAME_RUNNING || !race->car_count ||
        race->car_count > P2E_NETRACE_CARS) return 0;
    if (!p2e_netgame_client_newer(&client->link, race->next_tick)) return 0;
    if (race->scene_id != client->link.scene_id) {
        /* Another race scene of this game: the caller loads it, then enters it. */
        const uint32_t entry = scene_entry(client->link.pak, race->scene_id);
        if (entry == P2E_NONE || !race_scene(client->link.pak, entry)) {
            ++client->link.mismatched;
            return 0;
        }
        take_match(client, race);
        p2e_netgame_client_advance(&client->link, race->next_tick, ack);
        client->waiting = *race;
        client->have_waiting = 1;
        client->want_scene = entry;
        return 1;
    }
    apply(client, world, race);
    client->want_scene = P2E_NONE;
    client->have_waiting = 0;
    p2e_netgame_client_advance(&client->link, race->next_tick, ack);
    reconcile(client, world, race);
    draw_cars(client, world);
    return 1;
}

P2eResult p2e_netrace_client_entered(P2eNetRaceClient *client, P2eWorld *world)
{
    P2eResult result;
    if (!client || !world) return P2E_ERR_FORMAT;
    result = bind(client, world);
    if (result != P2E_OK) return result;
    client->link.scene_id = client->link.pak->entries[world->scene_entry].asset_id;
    forget_prediction(client);
    forget_snapshots(client);
    ++client->scene_loads;
    if (world->scene_entry == client->want_scene) client->want_scene = P2E_NONE;
    if (client->have_waiting && client->waiting.scene_id == client->link.scene_id) {
        apply(client, world, &client->waiting);
        draw_cars(client, world);
    }
    client->have_waiting = 0;
    return P2E_OK;
}

P2eNetAction p2e_netrace_client_send(P2eNetRaceClient *client, P2eWorld *world, P2eNetClient *session,
                                     uint64_t now_ms, const P2eNetInputSample *held, P2eNetSend send, void *context)
{
    uint32_t tick;
    P2eNetAction result;
    if (!client || !world || !held) return P2E_NET_IGNORED;
    tick = client->link.input_tick;
    client->link.view_lag = 0;
    result = p2e_netgame_client_send(&client->link, session, now_ms, held, send, context);
    /* The clock moves when a command is made, sent or not. */
    if (client->link.input_tick != tick) {
        P2eNetRaceCommand *command = &client->history[tick % P2E_NETRACE_HISTORY];
        P2eInput input;
        p2e_netgame_input(held, &input);
        p2e_netrace_controls(&input, &command->controls);
        command->tick = tick;
        command->held = 1;
        client->end = tick + 1u;
        if (client->known) {
            ++client->stats.commands;
            run(client, world, &command->controls);
        }
    }
    return result;
}

void p2e_netrace_client_tick(P2eNetRaceClient *client, P2eWorld *world)
{
    unsigned k;
    if (!client || !world || !client->link.have_snapshot) return;
    advance_clock(client);
    for (k = 0; k < 3; ++k) client->offset[k] *= P2E_NETRACE_BLEND;
    client->yaw_offset *= P2E_NETRACE_BLEND;
    draw_cars(client, world);
    p2e_view_update(world, DT);
}

void p2e_netrace_client_authority(P2eNetRaceClient *client, P2eWorld *world)
{
    const P2eNetRace *latest;
    unsigned n;
    if (!client || !world || !client->count) return;
    latest = at(client, 0);
    for (n = 0; n < latest->car_count && n < P2E_NETRACE_CARS; ++n) {
        P2eVehicleState s = *p2e_vehicle(world, client->entity[n]);
        state_of(&s, &latest->cars[n]);
        show(client, world, n, &s, (latest->cars[n].flags & P2E_NET_CAR_ACTIVE) != 0);
    }
    p2e_world_transforms(world);
}

/* How far round the race a state is, in gates. */
static uint32_t gates_passed(const P2eWorld *world, const P2eVehicleState *s)
{
    const uint32_t n = p2e_race_checkpoints(world);
    return s->lap * n + (s->checkpoint ? s->checkpoint : n);
}

void p2e_netrace_client_pilot(P2eNetRaceClient *client, P2eWorld *world, P2eNetInputSample *held)
{
    P2eVehicleState *p, before;
    float steer;
    memset(held, 0, sizeof *held);
    if (!client || !world || !predicting(client) || !client->state.control) {
        if (client) client->pilot_live = 0;
        return;
    }
    p = &client->pilot;
    before = *p;
    *p = client->state;
    if (client->pilot_live && client->pilot_serial == client->serial) {
        /* The prediction does not run the race: the pilot passes the gates itself, and takes the server's
         * count only when that is ahead of its own. */
        p->stuck_steps = before.stuck_steps;
        p->reverse_steps = before.reverse_steps;
        if (gates_passed(world, &before) >= gates_passed(world, p)) {
            p->lap = before.lap;
            p->checkpoint = before.checkpoint;
            p->finish_steps = before.finish_steps;
        }
        p->point = before.point;
        p2e_vehicle_follow(world, p, client->pilot_was);
    }
    client->pilot_live = 1;
    client->pilot_serial = client->serial;
    memcpy(client->pilot_was, p->position, sizeof client->pilot_was);
    if (!p2e_vehicle_computer(world, p, P2E_NETRACE_PILOT_SKILL)) return;
    steer = p->steer * 32767.0f;
    held->left_x = (int16_t)(steer > 32767.0f ? 32767.0f : steer < -32767.0f ? -32767.0f : steer);
    if (p->throttle > 0.0f) held->buttons |= P2E_PAD_CROSS;
    if (p->brake > 0.0f) held->buttons |= P2E_PAD_SQUARE;
    if (p->handbrake) held->buttons |= P2E_PAD_CIRCLE;
}

/* --- As p2e_netplay_init takes it ------------------------------------------ */

static void play_reset(void *self) { p2e_netrace_client_reset((P2eNetRaceClient *)self); }

static void play_slot(void *self, P2eWorld *world, unsigned slot)
{
    p2e_netrace_client_slot((P2eNetRaceClient *)self, world, slot);
}

static P2eNetAction play_receive(void *self, P2eWorld *world, P2eNetClient *session, uint64_t now_ms,
                                 const P2eUdpEndpoint *peer, const uint8_t *data, size_t length)
{
    static P2eNetRace race;
    P2eNetRaceClient *client = (P2eNetRaceClient *)self;
    const P2eNetAction action = p2e_net_client_receive_race(session, now_ms, peer, data, length, &race);
    if (action != P2E_NET_DELIVERED) return action;
    /* Tick 0 is a server that has not begun: nothing to follow yet, but its match is told. */
    if (client->link.have_snapshot || race.next_tick) p2e_netrace_client_snapshot(client, world, &race, &session->snapshot_ack);
    else take_match(client, &race);
    return action;
}

static void play_send(void *self, P2eWorld *world, P2eNetClient *session, uint64_t now_ms,
                      const P2eNetInputSample *held, P2eNetSend send, void *context)
{
    p2e_netrace_client_send((P2eNetRaceClient *)self, world, session, now_ms, held, send, context);
}

static void play_tick(void *self, P2eWorld *world) { p2e_netrace_client_tick((P2eNetRaceClient *)self, world); }

P2eNetPlayGame p2e_netrace_playing(P2eNetRaceClient *client, P2eWorld *world)
{
    P2eNetPlayGame game = {0};
    if (!client || !world) return game;
    game.self = client;
    game.world = world;
    game.link = &client->link;
    game.match = &client->match;
    game.fingerprint = p2e_netrace_fingerprint(client->link.pak);
    game.reset = play_reset;
    game.slot = play_slot;
    game.receive = play_receive;
    game.send = play_send;
    game.tick = play_tick;
    return game;
}
