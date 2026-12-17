#include "p2e/netparty.h"
#include "netgame_internal.h"
#include "p2e/save.h"

#include <math.h>
#include <string.h>

P2E_STATIC_ASSERT(netparty_vars, P2E_NET_PARTY_VARS <= P2E_VARS && P2E_PARTY_VAR < P2E_NET_PARTY_VARS &&
                                     P2E_PARTY_LEAD_VAR < P2E_NET_PARTY_VARS);
P2E_STATIC_ASSERT(netparty_data, P2E_NET_PARTY_ITEMS == P2E_DATA_ITEMS && P2E_NET_PARTY_QUESTS == P2E_DATA_QUESTS);

/* What clips[] holds besides the forced clip: that a script is attached. */
#define SCRIPTED 0x80u
/* A thing drawn further than this from where it goes next is put there. */
#define SNAP 48.0f

uint64_t p2e_netparty_fingerprint(const P2ePak *pak)
{
    static const char profile[] = "MERCURY-PARTY-1";
    uint64_t hash = UINT64_C(14695981039346656037);
    unsigned i;
    for (i = 0; i < sizeof profile - 1u; ++i) hash = (hash ^ (uint8_t)profile[i]) * UINT64_C(1099511628211);
    for (i = 0; i < 8; ++i)
        hash = (hash ^ (uint8_t)(pak->header->content_hash >> (8 * i))) * UINT64_C(1099511628211);
    return hash;
}

static const void *section(const P2eSceneHeader *s, int which) { return (const uint8_t *)s + s->section[which].offset; }

/* The scene entry with this asset ID, or P2E_NONE. */
static uint32_t scene_of(const P2ePak *pak, uint64_t id)
{
    uint32_t i;
    for (i = 0; i < pak->header->asset_count; ++i)
        if (pak->entries[i].type == P2E_ASSET_SCENE && pak->entries[i].asset_id == id) return i;
    return P2E_NONE;
}

P2eResult p2e_netparty_check(const P2ePak *pak, uint64_t guest_id)
{
    uint32_t i;
    if (!pak || !pak->header) return P2E_ERR_FORMAT;
    for (i = 0; i < pak->header->asset_count; ++i) {
        const P2eSceneHeader *s;
        if (pak->entries[i].type != P2E_ASSET_SCENE) continue;
        s = (const P2eSceneHeader *)p2e_pak_blob(pak, i);
        if (!s) return P2E_ERR_NOT_LOADED;
        if (s->section[P2E_SEC_ENTITY].count > P2E_NET_PARTY_ENTITIES) return P2E_ERR_LIMIT;
        if (!s->section[P2E_SEC_ENTITY].count) return P2E_ERR_FORMAT;
        if (s->section[P2E_SEC_PLAYER].count && p2e_pak_entity_index(pak, i, guest_id) == P2E_NONE)
            return P2E_ERR_FORMAT;
    }
    return P2E_OK;
}

/* --- Both ------------------------------------------------------------------ */

static float rounded(float scaled, float limit)
{
    scaled = floorf(scaled + 0.5f);
    if (scaled != scaled) return 0.0f;
    return scaled > limit ? limit : scaled < -limit ? -limit : scaled;
}

static int16_t quarter(float position) { return (int16_t)rounded(position * 4.0f, 32767.0f); }

unsigned p2e_netparty_capture(const P2eWorld *w, const P2eGame *game, uint32_t guest,
                              const P2ePlayerState *const bodies[P2E_NET_PARTY_PLAYERS], unsigned here,
                              P2eNetParty *out)
{
    const P2eEntity *authored = (const P2eEntity *)section(w->scene, P2E_SEC_ENTITY);
    const uint32_t first = p2e_player(w);
    const uint32_t count = p2e_entity_count(w);
    unsigned omitted = 0;
    uint32_t i;
    memset(out, 0, sizeof *out);
    out->scene_id = w->pak->entries[w->scene_entry].asset_id;
    out->entity_count = (uint16_t)count;
    for (i = 0; i < count && i < P2E_NET_PARTY_ENTITIES; ++i) {
        const P2eEntity *now = &w->entities[i];
        P2eNetPartyMoved *m;
        unsigned clip;
        int16_t x, y;
        if (now->flags & P2E_ENTITY_ENABLED) out->enabled[i / 8u] |= (uint8_t)(1u << (i % 8u));
        /* What cannot be seen need not be placed; it is once it can be. */
        if (i == first || i == guest || !p2e_enabled(w, i)) continue;
        clip = w->clips[i] & ~SCRIPTED;
        x = quarter(now->position[0]);
        y = quarter(now->position[1]);
        if (x == quarter(authored[i].position[0]) && y == quarter(authored[i].position[1]) && !clip) continue;
        if (out->moved_count == P2E_NET_PARTY_MOVED) {
            ++omitted;
            continue;
        }
        m = &out->moved[out->moved_count++];
        m->entity = (uint16_t)i;
        m->x = x;
        m->y = y;
        m->clip = (uint8_t)clip;
    }
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i) {
        const uint32_t entity = i ? guest : first;
        P2eNetPartyPlayer *player = &out->players[i];
        unsigned clip;
        if (entity == P2E_NONE || entity >= count) continue;
        clip = w->clips[entity] & ~SCRIPTED;
        player->x = (int32_t)rounded(w->entities[entity].position[0] * 256.0f, 2147483520.0f);
        player->y = (int32_t)rounded(w->entities[entity].position[1] * 256.0f, 2147483520.0f);
        player->clip = (uint8_t)(clip ? clip - 1u : bodies[i]->clip < P2E_CLIP_COUNT ? bodies[i]->clip : 0u);
        player->flags = (uint8_t)((((here >> i) & 1u) && p2e_enabled(w, entity) ? P2E_NET_PARTY_HERE : 0u) |
                                  (bodies[i]->facing_left ? P2E_NET_PARTY_FACE_LEFT : 0u));
    }
    out->fade = (uint8_t)rounded(w->fade * 255.0f, 255.0f);
    out->dialogue = w->dialogue;
    out->node = w->dialogue ? w->dialogue_node : 0;
    out->focus = w->menu_focus < count ? (uint16_t)w->menu_focus : P2E_NET_PARTY_NO_FOCUS;
    memcpy(out->highlight, w->menu_highlight, sizeof out->highlight);
    for (i = 0; i < P2E_NET_PARTY_VARS; ++i) out->var[i] = game->var[i];
    if (w->pak->game_data.header) {
        out->item_count = (uint8_t)w->pak->game_data.header->items;
        out->quest_count = (uint8_t)w->pak->game_data.header->quests;
    }
    memcpy(out->items, game->inventory, out->item_count);
    memcpy(out->stages, game->stages, out->quest_count);
    memcpy(out->equipped, game->equipped, sizeof out->equipped);
    return omitted;
}

/* --- Server ---------------------------------------------------------------- */

static uint32_t body_of(const P2eNetPartyServer *server, unsigned slot)
{
    return slot ? server->guest : p2e_player(&server->world);
}

static unsigned seated(const P2eNetPartyServer *server)
{
    unsigned i, here = 0;
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i)
        if (server->slots[i].session) here |= 1u << i;
    return here;
}

/* A body is in the level while its seat is taken. One brought back stands
 * beside its partner, or at its own start without one. */
static void seat_bodies(P2eNetPartyServer *server, unsigned here)
{
    P2eWorld *w = &server->world;
    unsigned i;
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i) {
        const uint32_t entity = body_of(server, i), partner = body_of(server, i ^ 1u);
        P2ePlayerState *state = i ? &server->actors.others[0] : &w->player;
        const int in = (w->entities[entity].flags & P2E_ENTITY_ENABLED) != 0;
        if (!((here >> i) & 1u)) {
            if (in) p2e_despawn(w, entity);
            continue;
        }
        if (in) continue;
        p2e_activate(w, entity);
        state->velocity[0] = state->velocity[1] = 0.0f;
        state->clip = P2E_CLIP_IDLE;
        if (w->entities[partner].flags & P2E_ENTITY_ENABLED) {
            w->entities[entity].position[0] = w->entities[partner].position[0];
            w->entities[entity].position[1] = w->entities[partner].position[1];
        }
        ++server->rejoins;
    }
    p2e_world_transforms(w);
}

static P2eResult enter(P2eNetPartyServer *server, uint32_t scene)
{
    P2eWorld *w = &server->world;
    P2eResult result = p2e_world_init(w, server->pak, scene, server->arena, server->arena_size);
    unsigned i, here;
    if (result != P2E_OK) return result;
    server->unbound_scripts = p2e_world_bind(w, server->behaviours, server->behaviour_count, &server->game);
    w->script_roles = P2E_SCRIPTS_RULES;
    server->bound = 0;
    server->guest = P2E_NONE;
    if (!w->scene->section[P2E_SEC_PLAYER].count) return P2E_OK;
    server->guest = p2e_pak_entity_index(server->pak, scene, server->guest_id);
    if (server->guest == P2E_NONE) return P2E_ERR_FORMAT;
    w->entities[server->guest].flags |= P2E_ENTITY_ENABLED; /* authored disabled, for single player */
    p2e_world_transforms(w);
    result = p2e_actors_bind(&server->actors, w, server->guest_id);
    if (result != P2E_OK) return result;
    server->bound = 1;
    /* Everyone seated starts at their own place; the others are not there. */
    here = seated(server);
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i)
        if (!((here >> i) & 1u)) p2e_despawn(w, body_of(server, i));
    p2e_world_transforms(w);
    return P2E_OK;
}

P2eResult p2e_netparty_server_init(P2eNetPartyServer *server, const P2eNetPartyConfig *config)
{
    if (!server || !config || !config->pak) return P2E_ERR_FORMAT;
    memset(server, 0, sizeof *server);
    server->pak = config->pak;
    server->arena = config->arena;
    server->arena_size = config->arena_size;
    server->guest_id = config->guest_id;
    server->behaviours = config->behaviours;
    server->behaviour_count = config->behaviour_count;
    server->guest = P2E_NONE;
    server->status = p2e_netparty_check(config->pak, config->guest_id);
    if (server->status == P2E_OK) server->status = enter(server, config->pak->header->startup_scene);
    return server->status;
}

void p2e_netparty_server_slot(P2eNetPartyServer *server, unsigned slot, uint32_t session)
{
    if (server && slot < P2E_NET_PARTY_PLAYERS) p2e_netgame_slot_session(&server->slots[slot], session);
}

void p2e_netparty_server_input(P2eNetPartyServer *server, unsigned slot, const P2eNetInput *input)
{
    if (server && input && slot < P2E_NET_PARTY_PLAYERS)
        p2e_netgame_slot_input(&server->slots[slot], server->tick, input);
}

static P2eResult change_scene(P2eNetPartyServer *server)
{
    P2eResult result;
    if (server->world.next_scene == P2E_NONE) return P2E_OK;
    result = enter(server, server->world.next_scene);
    if (result == P2E_OK) ++server->scene_changes;
    return result;
}

/* The step's sounds, newest first, numbered so that a client plays each once. */
static void keep_sounds(P2eNetPartyServer *server)
{
    P2eWorld *w = &server->world;
    uint32_t i;
    for (i = 0; i < w->sound_count && i < P2E_MAX_SOUND_EVENTS; ++i) {
        memmove(server->sounds + 1, server->sounds, sizeof server->sounds - sizeof server->sounds[0]);
        server->sounds[0] = (uint16_t)w->sounds[i].sound;
        ++server->sound_newest;
        if (server->sound_count < P2E_NET_PARTY_SOUNDS) ++server->sound_count;
    }
    w->sound_count = 0;
    w->sound_steps = 0;
    w->bus_set = 0;
}

P2eResult p2e_netparty_server_step(P2eNetPartyServer *server)
{
    P2eActorCommand commands[P2E_NET_PARTY_PLAYERS];
    P2eInput inputs[P2E_NET_PARTY_PLAYERS] = {{0}};
    uint32_t count = 0;
    unsigned i, here;
    if (!server) return P2E_ERR_FORMAT;
    if (server->status == P2E_OK) server->status = change_scene(server);
    if (server->status != P2E_OK) return server->status;
    here = seated(server);
    server->game.var[P2E_PARTY_VAR] = (int32_t)(4u | here);
    if (!here) return P2E_OK; /* the game waits for someone to play it */
    if (server->bound) seat_bodies(server, here);
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i)
        if ((here >> i) & 1u) p2e_netgame_slot_command(&server->slots[i], server->tick, &inputs[i]);
    if (server->bound) {
        for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i) {
            if (!((here >> i) & 1u)) continue;
            commands[count].tick = server->actors.tick;
            commands[count].slot = i;
            commands[count++].input = inputs[i];
        }
        server->status = p2e_actors_step(&server->actors, &server->world, commands, count);
        if (server->status != P2E_OK) return server->status;
    } else {
        /* A scene without bodies is one menu: the first seated player's. */
        const unsigned leader = (here & 1u) ? 0u : 1u;
        server->game.var[P2E_PARTY_LEAD_VAR] = (int32_t)leader;
        p2e_world_update(&server->world, 1.0f / 60.0f, &inputs[leader]);
    }
    ++server->tick;
    keep_sounds(server);
    p2e_save_service(&server->world, NULL); /* no storage on this server */
    server->status = change_scene(server);
    return server->status;
}

int p2e_netparty_server_snapshot_due(const P2eNetPartyServer *server)
{
    return server && server->status == P2E_OK && server->tick % P2E_NETGAME_SNAPSHOT_TICKS == 0;
}

int p2e_netparty_server_snapshot(P2eNetPartyServer *server, P2eNetParty *snapshot)
{
    const P2ePlayerState *bodies[P2E_NET_PARTY_PLAYERS];
    unsigned omitted;
    if (!server || !snapshot || server->status != P2E_OK) return 0;
    bodies[0] = &server->world.player;
    bodies[1] = &server->actors.others[0];
    omitted = p2e_netparty_capture(&server->world, &server->game, server->guest, bodies, seated(server), snapshot);
    snapshot->next_tick = server->tick;
    snapshot->sound_newest = server->sound_newest;
    snapshot->sound_count = server->sound_count;
    memcpy(snapshot->sounds, server->sounds, sizeof snapshot->sounds);
    if (snapshot->moved_count + omitted > server->most_moved) server->most_moved = snapshot->moved_count + omitted;
    server->omitted_moved += omitted;
    return 1;
}

/* --- Client ---------------------------------------------------------------- */

static void bind_views(P2eNetPartyClient *client, P2eWorld *world)
{
    p2e_world_bind(world, client->behaviours, client->behaviour_count, &client->game);
    world->script_roles = P2E_SCRIPTS_VIEW;
    world->view_slot = client->slot;
    client->moving_count = 0;
    client->smooth = 0;
    client->applied = 0;
}

P2eResult p2e_netparty_client_init(P2eNetPartyClient *client, P2eWorld *world, const P2ePak *pak,
                                   void *arena, size_t arena_size, uint64_t guest_id,
                                   const P2eBehaviour *behaviours, uint32_t behaviour_count)
{
    P2eResult result;
    if (!client || !world || !pak) return P2E_ERR_FORMAT;
    result = p2e_netparty_check(pak, guest_id);
    if (result != P2E_OK) return result;
    result = p2e_world_init(world, pak, pak->header->startup_scene, arena, arena_size);
    if (result != P2E_OK) return result;
    memset(client, 0, sizeof *client);
    client->link.pak = pak;
    client->link.scene_id = pak->entries[world->scene_entry].asset_id;
    client->guest_id = guest_id;
    client->behaviours = behaviours;
    client->behaviour_count = behaviour_count;
    client->want_scene = P2E_NONE;
    bind_views(client, world);
    return P2E_OK;
}

void p2e_netparty_client_reset(P2eNetPartyClient *client)
{
    const P2ePak *pak;
    uint64_t scene;
    if (!client) return;
    pak = client->link.pak;
    scene = client->link.scene_id;
    memset(&client->link, 0, sizeof client->link);
    client->link.pak = pak;
    client->link.scene_id = scene;
    client->want_scene = P2E_NONE;
    client->have_latest = 0;
    client->applied = 0;
    client->heard_any = 0;
    client->moving_count = 0;
    client->smooth = 0;
}

void p2e_netparty_client_slot(P2eNetPartyClient *client, P2eWorld *world, unsigned slot)
{
    if (!client || !world || slot >= P2E_NET_PARTY_PLAYERS) return;
    client->slot = (uint8_t)slot;
    world->view_slot = (uint8_t)slot;
}

static uint32_t body_entity(const P2eNetPartyClient *client, const P2eWorld *w, unsigned slot)
{
    if (!w->scene->section[P2E_SEC_PLAYER].count) return P2E_NONE;
    return slot ? p2e_pak_entity_index(w->pak, w->scene_entry, client->guest_id) : p2e_player(w);
}

/* Whether the snapshot can be of this scene of this PAK. */
static int fits(const P2eNetPartyClient *client, uint32_t scene, const P2eNetParty *s)
{
    const P2ePak *pak = client->link.pak;
    const P2eSceneHeader *header = (const P2eSceneHeader *)p2e_pak_blob(pak, scene);
    const P2eData *data = &pak->game_data;
    const unsigned items = data->header ? data->header->items : 0u;
    const unsigned quests = data->header ? data->header->quests : 0u;
    const unsigned dialogues = data->header ? data->header->dialogues : 0u;
    unsigned i;
    if (!header || s->entity_count != header->section[P2E_SEC_ENTITY].count) return 0;
    if (s->item_count != items || s->quest_count != quests || s->dialogue > dialogues ||
        s->moved_count > P2E_NET_PARTY_MOVED || s->sound_count > P2E_NET_PARTY_SOUNDS) return 0;
    if (s->dialogue && s->node >= data->dialogues[s->dialogue - 1u].nodes) return 0;
    for (i = 0; i < 3; ++i)
        if (s->equipped[i] > items) return 0;
    for (i = 0; i < s->moved_count; ++i)
        if (s->moved[i].entity >= s->entity_count || s->moved[i].clip > P2E_CLIP_COUNT) return 0;
    for (i = 0; i < s->sound_count; ++i)
        if (s->sounds[i] >= pak->header->asset_count || pak->entries[s->sounds[i]].type != P2E_ASSET_SOUND) return 0;
    return 1;
}

/* Put what is moving `part` of its way from where it was drawn to where it goes. */
static void place(P2eNetPartyClient *client, P2eWorld *w, float part)
{
    unsigned i;
    for (i = 0; i < client->moving_count; ++i) {
        float *position = w->entities[client->moving[i]].position;
        position[0] = client->from[i][0] + (client->to[i][0] - client->from[i][0]) * part;
        position[1] = client->from[i][1] + (client->to[i][1] - client->from[i][1]) * part;
    }
}

/* The world as the newest snapshot says. With `smooth`, what moved a little
 * goes there over the next ticks. */
static void apply(P2eNetPartyClient *client, P2eWorld *w, int smooth)
{
    const P2eNetParty *s = &client->latest;
    const P2eEntity *authored = (const P2eEntity *)section(w->scene, P2E_SEC_ENTITY);
    static float shown[P2E_NET_PARTY_ENTITIES][2];
    static uint8_t was[P2E_NET_PARTY_ENTITIES];
    const uint32_t count = p2e_entity_count(w);
    uint32_t bodies[P2E_NET_PARTY_PLAYERS], i;
    unsigned k;

    for (i = 0; i < count; ++i) {
        shown[i][0] = w->entities[i].position[0];
        shown[i][1] = w->entities[i].position[1];
        was[i] = (uint8_t)p2e_enabled(w, i);
    }
    for (i = 0; i < count; ++i) {
        P2eEntity *e = &w->entities[i];
        /* As authored, until the snapshot or a view says otherwise. */
        e->position[0] = authored[i].position[0];
        e->position[1] = authored[i].position[1];
        e->scale[0] = authored[i].scale[0];
        if (!client->applied || (((s->enabled[i / 8u] ^ client->enabled[i / 8u]) >> (i % 8u)) & 1u))
            e->flags = (e->flags & ~P2E_ENTITY_ENABLED) |
                       (((s->enabled[i / 8u] >> (i % 8u)) & 1u) ? P2E_ENTITY_ENABLED : 0u);
        w->clips[i] &= SCRIPTED;
    }
    memcpy(client->enabled, s->enabled, sizeof client->enabled);
    client->applied = 1;
    for (k = 0; k < s->moved_count; ++k) {
        const P2eNetPartyMoved *m = &s->moved[k];
        w->entities[m->entity].position[0] = (float)m->x / 4.0f;
        w->entities[m->entity].position[1] = (float)m->y / 4.0f;
        w->clips[m->entity] |= m->clip;
    }
    for (k = 0; k < P2E_NET_PARTY_PLAYERS; ++k) {
        const P2eNetPartyPlayer *p = &s->players[k];
        const int left = (p->flags & P2E_NET_PARTY_FACE_LEFT) != 0;
        P2ePlayerState *state = &client->body[k];
        bodies[k] = body_entity(client, w, k);
        if (bodies[k] >= count) continue;
        w->entities[bodies[k]].position[0] = (float)p->x / 256.0f;
        w->entities[bodies[k]].position[1] = (float)p->y / 256.0f;
        if (state->clip != p->clip) state->animation_time = 0.0f;
        state->clip = p->clip;
        state->facing_left = (uint8_t)left;
        if (!k) {
            w->player.clip = p->clip;
            w->player.facing_left = (uint8_t)left;
        } else {
            /* A second body has no player state to draw from. */
            w->clips[bodies[k]] = (uint8_t)((w->clips[bodies[k]] & SCRIPTED) | (p->clip + 1u));
            if (left) w->entities[bodies[k]].scale[0] = -authored[bodies[k]].scale[0];
        }
    }

    client->moving_count = 0;
    client->smooth = 0;
    if (smooth) {
        const unsigned total = P2E_NET_PARTY_PLAYERS + s->moved_count;
        for (k = 0; k < total; ++k) {
            const uint32_t entity = k < P2E_NET_PARTY_PLAYERS ? bodies[k] : s->moved[k - P2E_NET_PARTY_PLAYERS].entity;
            float dx, dy;
            unsigned n = client->moving_count;
            if (entity >= count || !was[entity] || !((s->enabled[entity / 8u] >> (entity % 8u)) & 1u)) continue;
            dx = w->entities[entity].position[0] - shown[entity][0];
            dy = w->entities[entity].position[1] - shown[entity][1];
            if ((dx == 0.0f && dy == 0.0f) || fabsf(dx) > SNAP || fabsf(dy) > SNAP) continue;
            client->moving[n] = (uint16_t)entity;
            client->from[n][0] = shown[entity][0];
            client->from[n][1] = shown[entity][1];
            client->to[n][0] = w->entities[entity].position[0];
            client->to[n][1] = w->entities[entity].position[1];
            ++client->moving_count;
        }
        place(client, w, 0.0f);
    }
    w->dialogue = s->dialogue;
    w->dialogue_node = s->node;
    w->menu_focus = s->focus < count ? s->focus : P2E_NONE;
    memcpy(w->menu_highlight, s->highlight, sizeof w->menu_highlight);
    w->fade = (float)s->fade / 255.0f;
    w->follow = client->slot < P2E_NET_PARTY_PLAYERS && bodies[client->slot] < count ? bodies[client->slot] + 1u : 0u;
    p2e_world_transforms(w);
}

/* Each numbered sound once; what was already past when we came is not played. */
static void hear(P2eNetPartyClient *client, P2eWorld *w)
{
    const P2eNetParty *s = &client->latest;
    unsigned fresh, i;
    if (!client->heard_any) {
        client->heard_any = 1;
        client->sound_heard = s->sound_newest;
        return;
    }
    fresh = (uint16_t)(s->sound_newest - client->sound_heard);
    if (fresh >= 0x8000u) return;
    if (fresh > s->sound_count) fresh = s->sound_count;
    for (i = fresh; i > 0; --i) p2e_play_sound(w, s->sounds[i - 1u]);
    client->sound_heard = s->sound_newest;
}

static void take_game(P2eNetPartyClient *client)
{
    const P2eNetParty *s = &client->latest;
    unsigned i;
    for (i = 0; i < P2E_NET_PARTY_VARS; ++i) client->game.var[i] = s->var[i];
    memset(client->game.inventory, 0, sizeof client->game.inventory);
    memset(client->game.stages, 0, sizeof client->game.stages);
    memcpy(client->game.inventory, s->items, s->item_count);
    memcpy(client->game.stages, s->stages, s->quest_count);
    memcpy(client->game.equipped, s->equipped, sizeof client->game.equipped);
}

int p2e_netparty_client_snapshot(P2eNetPartyClient *client, P2eWorld *world, const P2eNetParty *snapshot,
                                 const P2eNetWindow *ack)
{
    uint32_t scene;
    if (!client || !world || !snapshot || client->link.status != P2E_NETGAME_RUNNING) return 0;
    if (!p2e_netgame_client_newer(&client->link, snapshot->next_tick)) return 0;
    scene = scene_of(client->link.pak, snapshot->scene_id);
    if (scene == P2E_NONE || !fits(client, scene, snapshot)) {
        ++client->link.mismatched;
        return 0;
    }
    p2e_netgame_client_advance(&client->link, snapshot->next_tick, ack);
    client->latest = *snapshot;
    client->have_latest = 1;
    take_game(client);
    if (scene != world->scene_entry) {
        client->want_scene = scene; /* the caller loads it, then calls entered */
        return 1;
    }
    client->want_scene = P2E_NONE;
    client->link.scene_id = snapshot->scene_id;
    apply(client, world, 1);
    hear(client, world);
    return 1;
}

void p2e_netparty_client_entered(P2eNetPartyClient *client, P2eWorld *world)
{
    if (!client || !world) return;
    bind_views(client, world);
    client->link.scene_id = client->link.pak->entries[world->scene_entry].asset_id;
    if (client->want_scene == world->scene_entry) client->want_scene = P2E_NONE;
    ++client->loads;
    if (client->have_latest && client->latest.scene_id == client->link.scene_id) {
        apply(client, world, 0);
        hear(client, world);
    }
}

P2eNetAction p2e_netparty_client_send(P2eNetPartyClient *client, P2eNetClient *session, uint64_t now_ms,
                                      const P2eNetInputSample *held, P2eNetSend send, void *context)
{
    if (!client || !held) return P2E_NET_IGNORED;
    return p2e_netgame_client_send(&client->link, session, now_ms, held, send, context);
}

/* Whether the world holds the scene the newest snapshot is of. */
static int showing(const P2eNetPartyClient *client, const P2eWorld *world)
{
    return client->have_latest && client->link.have_snapshot &&
           client->link.pak->entries[world->scene_entry].asset_id == client->latest.scene_id;
}

void p2e_netparty_client_tick(P2eNetPartyClient *client, P2eWorld *world)
{
    if (!client || !world || !showing(client, world)) return;
    if (client->smooth < P2E_NETPARTY_SMOOTH_TICKS) ++client->smooth;
    place(client, world, (float)client->smooth / (float)P2E_NETPARTY_SMOOTH_TICKS);
    client->body[0].animation_time += 1.0f / 60.0f;
    client->body[1].animation_time += 1.0f / 60.0f;
    world->player.animation_time = client->body[0].animation_time;
    p2e_view_update(world, 1.0f / 60.0f);
}

void p2e_netparty_client_authority(P2eNetPartyClient *client, P2eWorld *world)
{
    if (!client || !world || !showing(client, world)) return;
    apply(client, world, 0);
}

/* --- As p2e_netplay_init takes it ------------------------------------------ */

static void play_reset(void *self) { p2e_netparty_client_reset((P2eNetPartyClient *)self); }

static void play_slot(void *self, P2eWorld *world, unsigned slot)
{
    p2e_netparty_client_slot((P2eNetPartyClient *)self, world, slot);
}

static P2eNetAction play_receive(void *self, P2eWorld *world, P2eNetClient *session, uint64_t now_ms,
                                 const P2eUdpEndpoint *peer, const uint8_t *data, size_t length)
{
    static P2eNetParty snapshot;
    P2eNetPartyClient *client = (P2eNetPartyClient *)self;
    const P2eNetAction action = p2e_net_client_receive_party(session, now_ms, peer, data, length, &snapshot);
    /* Tick 0 is the server waiting for players: nothing to follow yet. */
    if (action == P2E_NET_DELIVERED && (client->link.have_snapshot || snapshot.next_tick))
        p2e_netparty_client_snapshot(client, world, &snapshot, &session->snapshot_ack);
    return action;
}

static void play_send(void *self, P2eWorld *world, P2eNetClient *session, uint64_t now_ms,
                      const P2eNetInputSample *held, P2eNetSend send, void *context)
{
    (void)world;
    p2e_netparty_client_send((P2eNetPartyClient *)self, session, now_ms, held, send, context);
}

static void play_tick(void *self, P2eWorld *world) { p2e_netparty_client_tick((P2eNetPartyClient *)self, world); }

P2eNetPlayGame p2e_netparty_playing(P2eNetPartyClient *client, P2eWorld *world)
{
    P2eNetPlayGame game = {0};
    if (!client || !world) return game;
    game.self = client;
    game.world = world;
    game.link = &client->link;
    game.fingerprint = p2e_netparty_fingerprint(client->link.pak);
    game.reset = play_reset;
    game.slot = play_slot;
    game.receive = play_receive;
    game.send = play_send;
    game.tick = play_tick;
    return game;
}
