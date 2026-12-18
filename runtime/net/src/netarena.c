#include "p2e/netarena.h"
#include "netgame_internal.h"
#include "p2e/save.h"

#include <math.h>
#include <string.h>

#define PI 3.14159265f
/* The buttons the protocol carries. */
#define BUTTONS 0xfcf9u

P2E_STATIC_ASSERT(netarena_indices, P2E_MAX_ENTITIES <= UINT16_MAX);
P2E_STATIC_ASSERT(netarena_vars, P2E_NET_WORLD_VARS <= P2E_VARS);

uint64_t p2e_netarena_fingerprint(const P2ePak *pak)
{
    static const char profile[] = "MERCURY-FPS-2";
    uint64_t hash = UINT64_C(14695981039346656037);
    unsigned i;
    for (i = 0; i < sizeof profile - 1u; ++i) hash = (hash ^ (uint8_t)profile[i]) * UINT64_C(1099511628211);
    for (i = 0; i < 8; ++i)
        hash = (hash ^ (uint8_t)(pak->header->content_hash >> (8 * i))) * UINT64_C(1099511628211);
    return hash;
}

/* --- Wire units ------------------------------------------------------------ */

static float rounded(float scaled, float limit)
{
    scaled = floorf(scaled + 0.5f);
    if (scaled != scaled) return 0.0f;
    return scaled > limit ? limit : scaled < -limit ? -limit : scaled;
}

int32_t p2e_netarena_fine(float position) { return (int32_t)rounded(position * 256.0f, 2147483520.0f); }
int16_t p2e_netarena_coarse(float position) { return (int16_t)rounded(position * 64.0f, 32767.0f); }
int16_t p2e_netarena_unit(float component) { return (int16_t)rounded(component * 32767.0f, 32767.0f); }

int16_t p2e_netarena_angle(float radians)
{
    radians = fmodf(radians, 2.0f * PI);
    if (radians > PI) radians -= 2.0f * PI;
    if (radians < -PI) radians += 2.0f * PI;
    return (int16_t)rounded(radians / PI * 32767.0f, 32767.0f);
}

/* What the codec takes. */
static float held_coordinate(float value)
{
    if (value != value) return 0.0f;
    return value > P2E_NET_COORDINATE_MAX ? P2E_NET_COORDINATE_MAX
           : value < -P2E_NET_COORDINATE_MAX ? -P2E_NET_COORDINATE_MAX : value;
}

/* --- Shared ---------------------------------------------------------------- */

static const void *section(const P2eSceneHeader *s, int which) { return (const uint8_t *)s + s->section[which].offset; }

static int has(const uint8_t *mask, uint32_t i) { return (mask[i / 8u] >> (i % 8u)) & 1; }

static void unlisted(uint8_t *mask, uint32_t i)
{
    if (i < P2E_MAX_ENTITIES) mask[i / 8u] &= (uint8_t)~(1u << (i % 8u));
}

/* Every entity that is not on the 2D canvas and not an actor. */
static void choose_replicated(const P2eWorld *w, uint8_t *mask)
{
    const P2eSceneHeader *s = w->scene;
    uint32_t i;
    memset(mask, 0, P2E_NETARENA_MASK_BYTES);
    for (i = 0; i < p2e_entity_count(w); ++i) mask[i / 8u] |= (uint8_t)(1u << (i % 8u));
    for (i = 0; i < p2e_actor_count(w); ++i) unlisted(mask, p2e_actor_entity(w, i));
#define CANVAS(which, type)                                                               \
    for (i = 0; i < s->section[which].count; ++i) {                                       \
        const uint32_t entity = ((const type *)section(s, which))[i].entity;               \
        unlisted(mask, entity);                                                           \
    }
    CANVAS(P2E_SEC_SPRITE, P2eSprite)
    CANVAS(P2E_SEC_TEXT, P2eText)
    CANVAS(P2E_SEC_TILEMAP, P2eTilemap)
    CANVAS(P2E_SEC_PLAYER, P2ePlayer)
#undef CANVAS
}

/* --- Server ---------------------------------------------------------------- */

static int judge(void *context, const P2eWorld *w, uint32_t slot, const float origin[3], const float direction[3],
                 float reach, uint32_t ignore, P2eShot *shot)
{
    P2eNetArenaServer *server = (P2eNetArenaServer *)context;
    const uint32_t behind = slot < server->players ? server->slots[slot].lag : 0u;
    return p2e_lag_hitscan(&server->lag, w, server->tick, behind, origin, direction, reach, ignore, shot);
}

/* The entity of actor `i`, or P2E_NONE: with one player no set is bound and the
 * second body stays as authored. */
static uint32_t actor_entity(const P2eNetArenaServer *server, unsigned i)
{
    if (!i) return p2e_player(&server->world);
    return i == 1 ? server->guest : p2e_actor_entity(&server->world, i);
}

static P2eResult enter(P2eNetArenaServer *server, uint32_t scene)
{
    P2eWorld *w = &server->world;
    P2eResult result = p2e_world_init(w, server->pak, scene, server->arena, server->arena_size);
    if (result != P2E_OK) return result;
    server->unbound_scripts = p2e_world_bind(w, server->behaviours, server->behaviour_count, &server->game);
    w->script_roles = P2E_SCRIPTS_RULES;
    w->shot_judge = judge;
    w->shot_context = server;
    p2e_lag_reset(&server->lag);
    if (!w->scene->section[P2E_SEC_FPS_PLAYER].count) return P2E_ERR_FORMAT;
    /* A scene entered puts every actor somewhere else. */
    {
        unsigned i;
        for (i = 0; i < P2E_ACTOR_SLOTS; ++i) {
            ++server->serial[i];
            server->warps[i] = 0;
        }
    }
    server->guest = p2e_pak_entity_index(server->pak, scene, server->guest_id);
    if (server->guest == P2E_NONE) return P2E_ERR_FORMAT;
    if (server->players > 1) {
        uint32_t i;
        result = p2e_actors_bind(&server->actors, w, server->guest_id);
        for (i = 2; i < server->players && result == P2E_OK; ++i)
            result = p2e_actors_add(&server->actors, w, server->more_ids[i - 2u]);
        if (result != P2E_OK) return result;
    }
    choose_replicated(w, server->replicated);
    /* The second body is an actor's even when nobody is in it, and so are the
     * other people's, whom clients bind whether or not they play. */
    unlisted(server->replicated, server->guest);
    {
        unsigned i;
        for (i = 0; i < P2E_ACTOR_SLOTS - 2u; ++i)
            unlisted(server->replicated, p2e_pak_entity_index(server->pak, scene, server->more_ids[i]));
    }
    return P2E_OK;
}

/* The variable that tells the script it is hosted, and what limit applies. */
static void set_mode(P2eNetArenaServer *server, int playing)
{
    if (!server->lifecycle) return;
    p2e_set_var(&server->world, P2E_NETARENA_MODE_VAR,
                (int32_t)(P2E_NETARENA_HOSTED | (playing ? P2E_NETARENA_PLAYING : 0u) | (server->score_limit & 0xffu)));
}

/* One tick with no commands, so that the scripts' start hooks have run and the
 * world shows its first state while the lobby waits. */
static P2eResult prime(P2eNetArenaServer *server)
{
    P2eResult result = P2E_OK;
    if (server->players > 1) {
        P2eActorCommand none[1];
        result = p2e_actors_step(&server->actors, &server->world, none, 0);
    } else {
        P2eInput alone = {0};
        p2e_world_update(&server->world, 1.0f / 60.0f, &alone);
    }
    server->world.sound_count = 0;
    server->world.next_scene = P2E_NONE;
    server->world.pending_scene = P2E_NONE;
    return result;
}

/* Enter a map of the rotation, or the first at start: a fresh world, zero scores. */
static P2eResult load_map(P2eNetArenaServer *server, uint32_t scene)
{
    P2eResult result = enter(server, scene);
    if (result == P2E_OK && server->lifecycle) {
        result = prime(server);
        set_mode(server, 0);
        p2e_lag_record(&server->lag, &server->world, server->tick);
        ++server->loads;
    }
    return result;
}

P2eResult p2e_netarena_server_init(P2eNetArenaServer *server, const P2eNetArenaConfig *config)
{
    uint32_t i;
    if (!server || !config || !config->pak) return P2E_ERR_FORMAT;
    if (!config->players || config->players > P2E_ACTOR_SLOTS) return P2E_ERR_LIMIT;
    memset(server, 0, sizeof *server);
    server->pak = config->pak;
    server->arena = config->arena;
    server->arena_size = config->arena_size;
    server->guest_id = config->guest_id;
    memcpy(server->more_ids, config->more_ids, sizeof server->more_ids);
    server->behaviours = config->behaviours;
    server->behaviour_count = config->behaviour_count;
    server->players = config->players;
    if (config->match) {
        P2eNetMatchConfig match = *config->match;
        if (!config->rotation || match.seats != config->players || config->score_limit > 99u ||
            !p2e_netmatch_init(&server->match, &match))
            return P2E_ERR_LIMIT;
        server->lifecycle = 1;
        server->score_limit = config->score_limit;
        for (i = 0; i < server->match.config.maps; ++i) {
            /* Every map must be an arena map of this PAK: try it once. */
            server->rotation[i] = config->rotation[i];
            if (config->rotation[i] >= config->pak->header->asset_count ||
                config->pak->entries[config->rotation[i]].type != P2E_ASSET_SCENE)
                return P2E_ERR_FORMAT;
            server->status = enter(server, config->rotation[i]);
            if (server->status != P2E_OK) return server->status;
        }
        server->status = load_map(server, server->rotation[0]);
        return server->status;
    }
    server->status = enter(server, config->pak->header->startup_scene);
    return server->status;
}

void p2e_netarena_server_slot(P2eNetArenaServer *server, unsigned slot, uint32_t session)
{
    if (server && slot < server->players) p2e_netgame_slot_session(&server->slots[slot], session);
}

void p2e_netarena_server_input(P2eNetArenaServer *server, unsigned slot, const P2eNetInput *input,
                               const P2eNetWindow *ack)
{
    P2eNetInput believed;
    if (!server || !input || slot >= server->players) return;
    believed = *input;
    believed.view_lag = p2e_lag_claim(&server->lag, slot, input, ack);
    p2e_netgame_slot_input(&server->slots[slot], server->tick, &believed);
}

void p2e_netarena_server_sent(P2eNetArenaServer *server, unsigned slot, uint32_t sequence, uint32_t next_tick)
{
    if (server && slot < server->players) p2e_lag_sent(&server->lag, slot, sequence, next_tick);
}

static P2eResult change_scene(P2eNetArenaServer *server)
{
    P2eResult result;
    if (server->world.next_scene == P2E_NONE) return P2E_OK;
    result = enter(server, server->world.next_scene);
    if (result == P2E_OK) ++server->scene_changes;
    return result;
}

/* One tick of the world with the commands of the seats that hold a session. */
static P2eResult step_world(P2eNetArenaServer *server)
{
    P2eActorCommand commands[P2E_ACTOR_SLOTS];
    P2eInput alone = {0};
    uint32_t count = 0;
    unsigned i;
    for (i = 0; i < server->players; ++i) {
        P2eNetGameSlot *s = &server->slots[i];
        P2eActorCommand *command;
        if (!s->session) continue; /* no command: neutral */
        command = &commands[count++];
        command->tick = server->actors.tick;
        command->slot = i;
        p2e_netgame_slot_command(s, server->tick, &command->input);
    }
    if (server->players > 1) {
        const P2eResult result = p2e_actors_step(&server->actors, &server->world, commands, count);
        if (result != P2E_OK) return result;
    } else {
        if (count) alone = commands[0].input;
        p2e_world_update(&server->world, 1.0f / 60.0f, &alone);
    }
    server->world.sound_count = 0;
    p2e_save_service(&server->world, NULL); /* no storage on this server */
    return P2E_OK;
}

/* A seat nobody holds has no body in the match: a late joiner's comes with the
 * rules' next respawn, a leaver's goes when the seat is freed. */
static void hide_absent(P2eNetArenaServer *server)
{
    unsigned i;
    if (server->players < 2) return;
    for (i = 0; i < server->players; ++i) {
        const uint32_t entity = actor_entity(server, i);
        if (server->slots[i].session || entity == P2E_NONE) continue;
        if (p2e_enabled(&server->world, entity) || p2e_health(&server->world, entity)) {
            p2e_set_health(&server->world, entity, 0);
            p2e_despawn(&server->world, entity);
        }
    }
}

/* The scores are final: the leader of a time-up, or the rules' own winner. */
static void finish(P2eNetArenaServer *server, int timed_out)
{
    P2eWorld *w = &server->world;
    P2eNetArenaResult *r = &server->result;
    unsigned i, best = 0, tied = 0;
    if (timed_out && !p2e_var(w, P2E_NETARENA_WINNER_VAR)) {
        int32_t high = -1;
        for (i = 0; i < P2E_NETARENA_SIDES; ++i) {
            const int32_t score = p2e_var(w, i);
            if (score > high) {
                high = score;
                best = i;
                tied = 0;
            } else if (score == high) {
                tied = 1;
            }
        }
        p2e_set_var(w, P2E_NETARENA_WINNER_VAR, tied || high <= 0 ? P2E_NETARENA_DRAW : (int32_t)best + 1);
    }
    memset(r, 0, sizeof *r);
    r->number = server->match.number;
    r->map = server->match.map;
    r->scene_entry = w->scene_entry;
    r->ticks = server->tick - server->began_tick;
    for (i = 0; i < P2E_NETARENA_SIDES; ++i) r->scores[i] = p2e_var(w, i);
    r->winner = p2e_var(w, P2E_NETARENA_WINNER_VAR);
    r->timed_out = (uint8_t)timed_out;
    r->seated = server->match.seated;
    ++server->results;
    set_mode(server, 0);
}

/* The lifecycle's tick: the machine decides, then the world follows. */
static P2eResult step_lifecycle(P2eNetArenaServer *server)
{
    unsigned seated = 0, ready = 0, events, i;
    P2eResult result = P2E_OK;
    for (i = 0; i < server->players; ++i)
        if (server->slots[i].session) seated |= 1u << i;
    if (server->match.state != P2E_NETMATCH_PLAYING) {
        /* The commands are taken as in play, so that the queue moves on: the
         * only thing read of them is the ready button. */
        for (i = 0; i < server->players; ++i) {
            P2eInput held;
            if (!(seated & (1u << i))) continue;
            p2e_netgame_slot_command(&server->slots[i], server->tick, &held);
            if (held.buttons & (P2E_PAD_START | P2E_PAD_CROSS)) ready |= 1u << i;
        }
    }
    events = p2e_netmatch_tick(&server->match, seated, ready,
                               server->match.state == P2E_NETMATCH_PLAYING &&
                                   p2e_var(&server->world, P2E_NETARENA_WINNER_VAR) != 0);
    if (events & P2E_NETMATCH_LOAD_MAP) result = load_map(server, server->rotation[server->match.map]);
    if (result == P2E_OK && (events & P2E_NETMATCH_BEGIN)) {
        server->began_tick = server->tick;
        set_mode(server, 1);
        hide_absent(server);
    }
    if (events & P2E_NETMATCH_FINISH) finish(server, (events & P2E_NETMATCH_TIME_UP) != 0);
    if (result == P2E_OK && server->match.state == P2E_NETMATCH_PLAYING && !(events & P2E_NETMATCH_FINISH)) {
        result = step_world(server);
        /* The server alone changes maps. */
        server->world.next_scene = P2E_NONE;
        server->world.pending_scene = P2E_NONE;
        if (result == P2E_OK) hide_absent(server);
    }
    return result;
}

P2eResult p2e_netarena_server_step(P2eNetArenaServer *server)
{
    if (!server) return P2E_ERR_FORMAT;
    /* A caller may have asked for a scene between steps. */
    if (server->status == P2E_OK && !server->lifecycle) server->status = change_scene(server);
    if (server->status != P2E_OK) return server->status;
    server->status = server->lifecycle ? step_lifecycle(server) : step_world(server);
    if (server->status != P2E_OK) return server->status;
    ++server->tick;
    p2e_lag_record(&server->lag, &server->world, server->tick);
    if (!server->lifecycle) server->status = change_scene(server);
    return server->status;
}

int p2e_netarena_server_snapshot_due(const P2eNetArenaServer *server)
{
    return server && server->status == P2E_OK && server->tick % P2E_NETGAME_SNAPSHOT_TICKS == 0;
}

int p2e_netarena_server_snapshot(P2eNetArenaServer *server, P2eNetWorldSnapshot *snapshot)
{
    const P2eWorld *w;
    const P2eEntity *authored;
    uint32_t i, differing = 0;
    unsigned k;
    if (!server || !snapshot || server->status != P2E_OK) return 0;
    w = &server->world;
    authored = (const P2eEntity *)section(w->scene, P2E_SEC_ENTITY);
    memset(snapshot, 0, sizeof *snapshot);
    snapshot->scene_id = server->pak->entries[w->scene_entry].asset_id;
    snapshot->next_tick = server->tick;
    snapshot->actor_count = (uint8_t)(server->players < 2 ? 2 : server->players);
    if (server->lifecycle) {
        p2e_netmatch_info(&server->match, &snapshot->match);
    } else {
        snapshot->match.state = P2E_NETMATCH_PLAYING;
        snapshot->match.seats = (uint8_t)server->players;
        for (i = 0; i < server->players; ++i)
            if (server->slots[i].session) snapshot->match.seated |= (uint8_t)(1u << i);
    }
    for (i = 0; i < snapshot->actor_count; ++i) {
        const uint32_t entity = actor_entity(server, i);
        const P2ePlayerState *state = i ? &server->actors.others[i - 1u] : &w->player;
        P2eNetWorldActor *actor = &snapshot->actors[i];
        for (k = 0; k < 3; ++k) actor->position[k] = held_coordinate(w->entities[entity].position[k]);
        if (i < server->players) {
            const uint32_t buttons = server->players > 1 ? server->actors.slots[i].input.buttons
                                                         : w->previous_buttons;
            actor->yaw = p2e_netarena_angle(state->yaw);
            actor->pitch = p2e_netarena_angle(state->pitch);
            actor->rise = held_coordinate(state->rise);
            actor->buttons = (uint16_t)(buttons & BUTTONS);
            actor->flags = (uint8_t)((state->grounded ? P2E_NET_ACTOR_GROUNDED : 0u) |
                                     (w->visible[entity] && p2e_enabled(w, entity) ? P2E_NET_ACTOR_ACTIVE : 0u));
            if (state->warps != server->warps[i]) {
                server->warps[i] = state->warps;
                ++server->serial[i];
            }
        }
        actor->serial = server->serial[i];
    }
    for (i = 0; i < P2E_NET_WORLD_VARS; ++i) snapshot->var[i] = server->game.var[i];
    for (i = 0; i < p2e_entity_count(w); ++i) {
        const P2eEntity *now = &w->entities[i], *before = &authored[i];
        P2eNetWorldEntity *entry;
        if (!has(server->replicated, i)) continue;
        if (!((now->flags ^ before->flags) & P2E_ENTITY_ENABLED) &&
            !memcmp(now->position, before->position, sizeof now->position) &&
            !memcmp(now->rotation, before->rotation, sizeof now->rotation)) continue;
        if (differing++ >= P2E_NET_WORLD_ENTITIES) continue;
        entry = &snapshot->entities[snapshot->count++];
        entry->index = (uint16_t)i;
        entry->flags = (uint8_t)(now->flags & P2E_ENTITY_ENABLED);
        for (k = 0; k < 3; ++k) entry->position[k] = p2e_netarena_coarse(now->position[k]);
        for (k = 0; k < 4; ++k) entry->rotation[k] = p2e_netarena_unit(now->rotation[k]);
    }
    if (differing > server->most_entities) server->most_entities = differing;
    server->omitted_entities += differing - snapshot->count;
    return 1;
}

/* --- Client ---------------------------------------------------------------- */

P2eResult p2e_netarena_client_init(P2eNetArenaClient *client, P2eWorld *world, const P2ePak *pak,
                                   void *arena, size_t arena_size, uint64_t guest_id,
                                   const P2eBehaviour *behaviours, uint32_t behaviour_count)
{
    P2eResult result;
    if (!client || !world || !pak) return P2E_ERR_FORMAT;
    result = p2e_world_init(world, pak, pak->header->startup_scene, arena, arena_size);
    if (result != P2E_OK) return result;
    if (!world->scene->section[P2E_SEC_FPS_PLAYER].count) return P2E_ERR_FORMAT;
    memset(client, 0, sizeof *client);
    p2e_world_bind(world, behaviours, behaviour_count, &client->game);
    world->script_roles = P2E_SCRIPTS_VIEW;
    result = p2e_actors_bind(&client->actors, world, guest_id);
    if (result != P2E_OK) return result;
    client->link.pak = pak;
    client->link.scene_id = client->actors.scene_id;
    client->want_scene = P2E_NONE;
    client->behaviours = behaviours;
    client->behaviour_count = behaviour_count;
    client->guest_id = guest_id;
    choose_replicated(world, client->replicated);
    return P2E_OK;
}

P2eResult p2e_netarena_client_add(P2eNetArenaClient *client, P2eWorld *world, uint64_t id)
{
    P2eResult result;
    if (!client || !world || client->actors.world != world) return P2E_ERR_FORMAT;
    result = p2e_actors_add(&client->actors, world, id);
    if (result == P2E_OK) {
        client->more_ids[client->extra_players++] = id;
        choose_replicated(world, client->replicated);
    }
    return result;
}

static void reset_views(P2eNetArenaClient *client)
{
    const P2ePredictReplayBudget *budget = client->predict.budget;
    p2e_predict_reset(&client->predict);
    client->predict.budget = budget;
    client->pending_snapshot = 0;
    p2e_interpolate_reset(&client->interpolate);
}

void p2e_netarena_client_reset(P2eNetArenaClient *client)
{
    const P2ePak *pak;
    if (!client) return;
    pak = client->link.pak;
    memset(&client->link, 0, sizeof client->link);
    client->link.pak = pak;
    client->link.scene_id = client->actors.scene_id;
    client->want_scene = P2E_NONE;
    client->have_waiting = 0;
    memset(&client->match, 0, sizeof client->match);
    reset_views(client);
}

void p2e_netarena_client_slot(P2eNetArenaClient *client, P2eWorld *world, unsigned slot)
{
    if (!client || !world || slot >= p2e_actor_count(world)) return;
    client->slot = (uint8_t)slot;
    world->view_slot = (uint8_t)slot;
}

/* The PAK entry of the scene with this asset ID, or P2E_NONE. */
static uint32_t scene_entry(const P2ePak *pak, uint64_t id)
{
    uint32_t i;
    for (i = 0; i < pak->header->asset_count; ++i)
        if (pak->entries[i].type == P2E_ASSET_SCENE && pak->entries[i].asset_id == id) return i;
    return P2E_NONE;
}

static const P2eNetWorldSnapshot *newest(const P2eNetArenaClient *client)
{
    return &client->interpolate.ring[client->interpolate.newest];
}

/* The world at the render clock. One's own actor is predicted: only whether it
 * is there comes from the newest snapshot. */
static void draw_state(P2eNetArenaClient *client, P2eWorld *world)
{
    const P2eNetWorldSnapshot *from, *to, *latest = newest(client);
    float fraction;
    P2eEntity *own;
    if (!p2e_interpolate_around(&client->interpolate, &from, &to, &fraction)) return;
    p2e_interpolate_write(world, client->replicated, from, to, fraction, client->slot);
    own = &world->entities[client->actors.slots[client->slot].entity];
    own->flags = (own->flags & ~P2E_ENTITY_ENABLED) |
                 (client->slot < latest->actor_count &&
                          (latest->actors[client->slot].flags & P2E_NET_ACTOR_ACTIVE)
                      ? P2E_ENTITY_ENABLED : 0u);
}

/* A snapshot of this client's own scene: the variables at once, the actors and
 * the entities as the render clock reaches them, one's own actor predicted. */
static int apply_snapshot(P2eNetArenaClient *client, P2eWorld *world, const P2eNetWorldSnapshot *snapshot)
{
    uint32_t i;
    unsigned k;
    if (snapshot->actor_count > p2e_actor_count(world)) {
        ++client->link.mismatched;
        return 0;
    }
    for (k = 0; k < snapshot->count; ++k) {
        const uint32_t index = snapshot->entities[k].index;
        if (index >= p2e_entity_count(world) || !has(client->replicated, index)) {
            ++client->link.mismatched;
            return 0;
        }
    }
    p2e_interpolate_push(&client->interpolate, snapshot);
    for (i = 0; i < P2E_NET_WORLD_VARS; ++i) client->game.var[i] = snapshot->var[i];
    return 1;
}

static void take_match(P2eNetArenaClient *client, const P2eNetWorldSnapshot *snapshot)
{
    client->match.info = snapshot->match;
    client->match.seats = snapshot->match.seats ? snapshot->match.seats : snapshot->actor_count;
    client->match.seen = 1;
}

/* Predict against the level as the server now has it, then draw again. */
static void show_snapshot(P2eNetArenaClient *client, P2eWorld *world, const P2eNetWorldSnapshot *snapshot)
{
    p2e_interpolate_write(world, client->replicated, snapshot, snapshot, 0.0f, P2E_NONE);
    p2e_world_transforms(world);
    if (client->slot < snapshot->actor_count)
        p2e_predict_reconcile(&client->predict, world, client->slot, &snapshot->actors[client->slot],
                              snapshot->next_tick, client->link.input_tick);
    draw_state(client, world);
    p2e_predict_show(&client->predict, world, client->slot, 0);
    p2e_world_transforms(world);
}

int p2e_netarena_client_snapshot(P2eNetArenaClient *client, P2eWorld *world,
                                 const P2eNetWorldSnapshot *snapshot, const P2eNetWindow *ack)
{
    if (!client || !world || !snapshot || client->link.status != P2E_NETGAME_RUNNING ||
        client->actors.world != world || snapshot->count > P2E_NET_WORLD_ENTITIES || !snapshot->actor_count ||
        snapshot->actor_count > P2E_NET_WORLD_ACTORS) return 0;
    if (!p2e_netgame_client_newer(&client->link, snapshot->next_tick)) return 0;
    if (snapshot->scene_id != client->link.scene_id) {
        /* Another map of this game: the caller loads it, then enters it. */
        const uint32_t entry = scene_entry(client->link.pak, snapshot->scene_id);
        if (entry == P2E_NONE) {
            ++client->link.mismatched;
            return 0;
        }
        take_match(client, snapshot);
        p2e_netgame_client_advance(&client->link, snapshot->next_tick, ack);
        client->waiting = *snapshot;
        client->have_waiting = 1;
        client->pending_snapshot = 0;
        client->want_scene = entry;
        return 1;
    }
    if (!apply_snapshot(client, world, snapshot)) return 0;
    take_match(client, snapshot);
    client->want_scene = P2E_NONE;
    client->have_waiting = 0;
    p2e_netgame_client_advance(&client->link, snapshot->next_tick, ack);
    if (client->predict.budget) client->pending_snapshot = 1;
    else show_snapshot(client, world, snapshot);
    return 1;
}

void p2e_netarena_client_flush(P2eNetArenaClient *client, P2eWorld *world)
{
    if (!client || !world || !client->pending_snapshot) return;
    client->pending_snapshot = 0;
    show_snapshot(client, world, newest(client));
}

P2eResult p2e_netarena_client_entered(P2eNetArenaClient *client, P2eWorld *world)
{
    P2eResult result;
    unsigned i;
    if (!client || !world) return P2E_ERR_FORMAT;
    if (!world->scene->section[P2E_SEC_FPS_PLAYER].count) return P2E_ERR_FORMAT;
    p2e_world_bind(world, client->behaviours, client->behaviour_count, &client->game);
    world->script_roles = P2E_SCRIPTS_VIEW;
    memset(&client->actors, 0, sizeof client->actors);
    result = p2e_actors_bind(&client->actors, world, client->guest_id);
    if (result != P2E_OK) return result;
    /* A scene without a third or fourth player leaves them unbound: snapshots
     * with more actors are refused, as at the start. */
    for (i = 0; i < client->extra_players; ++i)
        if (p2e_actors_add(&client->actors, world, client->more_ids[i]) != P2E_OK) break;
    client->link.scene_id = client->link.pak->entries[world->scene_entry].asset_id;
    choose_replicated(world, client->replicated);
    reset_views(client);
    p2e_netarena_client_slot(client, world, client->slot);
    ++client->scene_loads;
    if (world->scene_entry == client->want_scene) client->want_scene = P2E_NONE;
    if (client->have_waiting && client->waiting.scene_id == client->link.scene_id) {
        if (apply_snapshot(client, world, &client->waiting)) show_snapshot(client, world, &client->waiting);
    }
    client->have_waiting = 0;
    return P2E_OK;
}

P2eNetAction p2e_netarena_client_send(P2eNetArenaClient *client, P2eWorld *world, P2eNetClient *session,
                                      uint64_t now_ms, const P2eNetInputSample *held, P2eNetSend send,
                                      void *context)
{
    uint32_t tick;
    P2eNetAction result;
    if (!client || !world || !held) return P2E_NET_IGNORED;
    tick = client->link.input_tick;
    /* How far behind this command what is on screen lies: the server judges a
     * shot there. */
    client->link.view_lag = 0;
    if (client->interpolate.count) {
        const uint32_t seen = client->interpolate.render +
                              (client->interpolate.part >= P2E_INTERPOLATE_PARTS / 2u ? 1u : 0u);
        const uint32_t behind = tick - seen;
        if (behind < UINT32_C(0x80000000))
            client->link.view_lag = (uint8_t)(behind > UINT8_MAX ? UINT8_MAX : behind);
    }
    result = p2e_netgame_client_send(&client->link, session, now_ms, held, send, context);
    /* The clock moves when a command is made, sent or not. */
    if (client->link.input_tick != tick &&
        (!client->match.seen || client->match.info.state == P2E_NETMATCH_PLAYING))
        p2e_predict_command(&client->predict, world, client->slot, tick, held);
    return result;
}

void p2e_netarena_client_tick(P2eNetArenaClient *client, P2eWorld *world)
{
    if (!client || !world || !client->link.have_snapshot) return;
    p2e_interpolate_advance(&client->interpolate);
    draw_state(client, world);
    p2e_predict_show(&client->predict, world, client->slot, 1);
    p2e_view_update(world, 1.0f / 60.0f);
}

void p2e_netarena_client_authority(P2eNetArenaClient *client, P2eWorld *world)
{
    if (!client || !world || !client->link.have_snapshot) return;
    p2e_interpolate_write(world, client->replicated, newest(client), newest(client), 0.0f, P2E_NONE);
    p2e_world_transforms(world);
}

/* --- As p2e_netplay_init takes it ------------------------------------------ */

static void play_reset(void *self) { p2e_netarena_client_reset((P2eNetArenaClient *)self); }

static void play_slot(void *self, P2eWorld *world, unsigned slot)
{
    p2e_netarena_client_slot((P2eNetArenaClient *)self, world, slot);
}

static P2eNetAction play_receive(void *self, P2eWorld *world, P2eNetClient *session, uint64_t now_ms,
                                 const P2eUdpEndpoint *peer, const uint8_t *data, size_t length)
{
    static P2eNetWorldSnapshot snapshot;
    P2eNetArenaClient *client = (P2eNetArenaClient *)self;
    const P2eNetAction action = p2e_net_client_receive_world(session, now_ms, peer, data, length, &snapshot);
    if (action != P2E_NET_DELIVERED) return action;
    /* Tick 0 is a server that has not begun: nothing to follow yet, but its match is told. */
    if (client->link.have_snapshot || snapshot.next_tick)
        p2e_netarena_client_snapshot(client, world, &snapshot, &session->snapshot_ack);
    else take_match(client, &snapshot);
    return action;
}

static void play_send(void *self, P2eWorld *world, P2eNetClient *session, uint64_t now_ms,
                      const P2eNetInputSample *held, P2eNetSend send, void *context)
{
    p2e_netarena_client_send((P2eNetArenaClient *)self, world, session, now_ms, held, send, context);
}

static void play_tick(void *self, P2eWorld *world) { p2e_netarena_client_tick((P2eNetArenaClient *)self, world); }

P2eNetPlayGame p2e_netarena_playing(P2eNetArenaClient *client, P2eWorld *world)
{
    P2eNetPlayGame game = {0};
    if (!client || !world) return game;
    game.self = client;
    game.world = world;
    game.link = &client->link;
    game.match = &client->match;
    game.fingerprint = p2e_netarena_fingerprint(client->link.pak);
    game.reset = play_reset;
    game.slot = play_slot;
    game.receive = play_receive;
    game.send = play_send;
    game.tick = play_tick;
    return game;
}
