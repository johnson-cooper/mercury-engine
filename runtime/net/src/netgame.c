#include "netgame_internal.h"
#include "p2e/save.h"

#include <math.h>
#include <string.h>

P2E_STATIC_ASSERT(netgame_actors, P2E_NET_SNAPSHOT_ACTORS == P2E_NETGAME_PLAYERS);
P2E_STATIC_ASSERT(netgame_window, (P2E_NETGAME_WINDOW & (P2E_NETGAME_WINDOW - 1u)) == 0 &&
                                      P2E_NETGAME_WINDOW <= 32u);
P2E_STATIC_ASSERT(netgame_scene_indices, P2E_MAX_ENTITIES <= UINT16_MAX);

#define HALF UINT32_C(0x80000000)

static uint64_t fnv64(uint64_t hash, const uint8_t *bytes, size_t length)
{
    size_t i;
    for (i = 0; i < length; ++i) hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    return hash;
}

uint64_t p2e_netgame_fingerprint(const P2ePak *pak)
{
    static const uint8_t profile[] = {'M', 'E', 'R', 'C', 'U', 'R', 'Y', '-', '2', 'D', '-', '1'};
    uint8_t content[8];
    unsigned i;
    for (i = 0; i < 8; ++i) content[i] = (uint8_t)(pak->header->content_hash >> (8 * i));
    return fnv64(fnv64(UINT64_C(14695981039346656037), profile, sizeof profile), content, sizeof content);
}

/* --- Server ---------------------------------------------------------------- */

static P2eResult bind_actors(P2eActorSet *actors, P2eWorld *world,
                             const uint64_t *actor_ids, uint32_t actor_id_count)
{
    uint32_t i;
    P2eResult result = P2E_ERR_FORMAT;
    for (i = 0; i < actor_id_count && result != P2E_OK; ++i)
        result = p2e_actors_bind(actors, world, actor_ids[i]);
    return result;
}

static P2eResult enter(P2eNetGameServer *server, uint32_t scene)
{
    P2eResult result = p2e_world_init(&server->world, server->pak, scene, server->arena, server->arena_size);
    if (result != P2E_OK) return result;
    server->unbound_scripts =
        p2e_world_bind(&server->world, server->behaviours, server->behaviour_count, &server->game);
    return bind_actors(&server->actors, &server->world, server->actor_ids, server->actor_id_count);
}

P2eResult p2e_netgame_server_init(P2eNetGameServer *server, const P2eNetGameConfig *config)
{
    if (!server || !config || !config->pak || !config->actor_ids || !config->actor_id_count)
        return P2E_ERR_FORMAT;
    if (config->actor_id_count > P2E_NETGAME_ACTOR_IDS) return P2E_ERR_LIMIT;
    memset(server, 0, sizeof *server);
    server->pak = config->pak;
    server->arena = config->arena;
    server->arena_size = config->arena_size;
    memcpy(server->actor_ids, config->actor_ids, config->actor_id_count * sizeof *server->actor_ids);
    server->actor_id_count = config->actor_id_count;
    server->behaviours = config->behaviours;
    server->behaviour_count = config->behaviour_count;
    server->status = enter(server, config->pak->header->startup_scene);
    return server->status;
}

void p2e_netgame_slot_session(P2eNetGameSlot *s, uint32_t session)
{
    P2eNetInputSample neutral = {0};
    if (s->session == session) return;
    s->session = session;
    s->last = neutral;
    s->queued = 0;
    s->lag = 0;
    s->missing = 0;
    s->started = 0;
}

void p2e_netgame_server_slot(P2eNetGameServer *server, unsigned slot, uint32_t session)
{
    if (server && slot < P2E_NETGAME_PLAYERS) p2e_netgame_slot_session(&server->slots[slot], session);
}

void p2e_netgame_slot_input(P2eNetGameSlot *s, uint32_t next_tick, const P2eNetInput *input)
{
    unsigned i;
    if (!s->session || !input->count || input->count > P2E_NET_INPUT_HISTORY) return;
    for (i = 0; i < input->count; ++i) {
        uint32_t tick = input->newest_tick - i, ahead = tick - next_tick;
        uint32_t index = tick % P2E_NETGAME_WINDOW, bit = UINT32_C(1) << index;
        if (ahead >= HALF) ++s->count.old;
        else if (ahead >= P2E_NETGAME_WINDOW) ++s->count.early;
        else if (s->queued & bit) ++s->count.duplicate;
        else {
            s->queue[index] = input->samples[i];
            s->lags[index] = input->view_lag;
            s->queued |= bit;
            ++s->count.accepted;
        }
    }
}

void p2e_netgame_server_input(P2eNetGameServer *server, unsigned slot, const P2eNetInput *input)
{
    if (server && input && slot < P2E_NETGAME_PLAYERS)
        p2e_netgame_slot_input(&server->slots[slot], server->tick, input);
}

/* The codec keeps axes within +-32767; clamp what did not come through it. */
static float axis(int16_t value)
{
    return value < -32767 ? -1.0f : (float)value / 32767.0f;
}

/* Enter the scene the world asks for, if it asks for one. */
static P2eResult change_scene(P2eNetGameServer *server)
{
    P2eResult result;
    if (server->world.next_scene == P2E_NONE) return P2E_OK;
    result = enter(server, server->world.next_scene);
    if (result == P2E_OK) ++server->scene_changes;
    return result;
}

void p2e_netgame_input(const P2eNetInputSample *sample, P2eInput *input)
{
    input->buttons = sample->buttons;
    input->left_x = axis(sample->left_x);
    input->left_y = axis(sample->left_y);
    input->right_x = axis(sample->right_x);
    input->right_y = axis(sample->right_y);
}

void p2e_netgame_slot_command(P2eNetGameSlot *s, uint32_t tick, P2eInput *input)
{
    const P2eNetInputSample neutral = {0};
    const uint32_t index = tick % P2E_NETGAME_WINDOW, bit = UINT32_C(1) << index;
    if (s->queued & bit) {
        s->last = s->queue[index];
        s->lag = s->lags[index]; /* a repeated command keeps it */
        s->queued &= ~bit;
        s->missing = 0;
        s->started = 1;
        ++s->count.applied;
    } else if (s->missing < P2E_NETGAME_REPEAT_TICKS) {
        ++s->missing;
        if (s->started) ++s->count.repeated;
    } else {
        s->last = neutral;
        s->lag = 0;
        if (s->started) ++s->count.neutral;
    }
    p2e_netgame_input(&s->last, input);
}

P2eResult p2e_netgame_server_step(P2eNetGameServer *server)
{
    P2eActorCommand commands[P2E_NETGAME_PLAYERS];
    uint32_t count = 0;
    unsigned i;
    if (!server) return P2E_ERR_FORMAT;
    /* A caller may have asked for a scene between steps. */
    if (server->status == P2E_OK) server->status = change_scene(server);
    if (server->status != P2E_OK) return server->status;
    for (i = 0; i < P2E_NETGAME_PLAYERS; ++i) {
        P2eNetGameSlot *s = &server->slots[i];
        P2eActorCommand *command;
        if (!s->session) continue; /* no command: neutral */
        command = &commands[count++];
        command->tick = server->actors.tick;
        command->slot = i;
        p2e_netgame_slot_command(s, server->tick, &command->input);
    }
    server->status = p2e_actors_step(&server->actors, &server->world, commands, count);
    if (server->status != P2E_OK) return server->status;
    ++server->tick;
    server->world.sound_count = 0;
    p2e_save_service(&server->world, NULL); /* no storage on this server */
    server->status = change_scene(server);
    return server->status;
}

int p2e_netgame_server_snapshot_due(const P2eNetGameServer *server)
{
    return server && server->status == P2E_OK && server->tick % P2E_NETGAME_SNAPSHOT_TICKS == 0;
}

/* 1/256 world units, rounded to nearest, held inside what the field carries. */
static int32_t quantize(float value)
{
    float scaled = floorf(value * 256.0f + 0.5f);
    if (scaled != scaled) return 0;
    if (scaled >= 2147483520.0f) return INT32_C(2147483520);
    if (scaled <= -2147483520.0f) return -INT32_C(2147483520);
    return (int32_t)scaled;
}

int p2e_netgame_server_snapshot(const P2eNetGameServer *server, P2eNetSnapshot *snapshot)
{
    unsigned i;
    if (!server || !snapshot || server->status != P2E_OK) return 0;
    snapshot->scene_id = server->actors.scene_id;
    snapshot->next_tick = server->tick;
    for (i = 0; i < P2E_NETGAME_PLAYERS; ++i) {
        const P2eActorSlot *slot = &server->actors.slots[i];
        const float *position = server->world.entities[slot->entity].position;
        snapshot->actors[i].entity_id = slot->entity_id;
        snapshot->actors[i].x = quantize(position[0]);
        snapshot->actors[i].y = quantize(position[1]);
    }
    return 1;
}

/* --- Client ---------------------------------------------------------------- */

P2eResult p2e_netgame_client_init(P2eNetGameClient *client, P2eWorld *world, const P2ePak *pak,
                                  void *arena, size_t arena_size,
                                  const uint64_t *actor_ids, uint32_t actor_id_count)
{
    P2eNetGameClient fresh = {0};
    P2eActorSet actors = {0};
    P2eResult result;
    uint32_t scene, i;
    if (!client || !world || !pak || !actor_ids || !actor_id_count) return P2E_ERR_FORMAT;
    if (actor_id_count > P2E_NETGAME_ACTOR_IDS) return P2E_ERR_LIMIT;
    fresh.pak = pak;
    for (scene = 0; scene < pak->header->asset_count; ++scene) {
        if (scene == pak->header->startup_scene || pak->entries[scene].type != P2E_ASSET_SCENE) continue;
        for (i = 0; i < actor_id_count; ++i)
            if (p2e_pak_entity_index(pak, scene, actor_ids[i]) != P2E_NONE) break;
        if (i == actor_id_count || p2e_world_init(world, pak, scene, arena, arena_size) != P2E_OK ||
            bind_actors(&actors, world, actor_ids, actor_id_count) != P2E_OK) continue;
        for (i = 0; i < P2E_NETGAME_PLAYERS; ++i)
            fresh.scene_actors[scene][i] = (uint16_t)(actors.slots[i].entity + 1u);
    }
    result = p2e_world_init(world, pak, pak->header->startup_scene, arena, arena_size);
    if (result != P2E_OK) return result;
    result = bind_actors(&actors, world, actor_ids, actor_id_count);
    if (result != P2E_OK) return result;
    fresh.scene_id = actors.scene_id;
    for (i = 0; i < P2E_NETGAME_PLAYERS; ++i) {
        fresh.actor_ids[i] = actors.slots[i].entity_id;
        fresh.entities[i] = actors.slots[i].entity;
    }
    *client = fresh;
    return P2E_OK;
}

static int known_transition(const P2eNetGameClient *client, const P2eNetSnapshot *snapshot)
{
    const P2ePak *pak = client->pak;
    uint32_t scene, slot;
    for (scene = 0; scene < pak->header->asset_count; ++scene) {
        const uint16_t *entities = client->scene_actors[scene];
        if (!entities[0] || pak->entries[scene].asset_id != snapshot->scene_id) continue;
        for (slot = 0; slot < P2E_NETGAME_PLAYERS; ++slot)
            if (p2e_pak_entity_id(pak, scene, entities[slot] - 1u) != snapshot->actors[slot].entity_id)
                return 0;
        return 1;
    }
    return 0;
}

/* Keep command ticks near the target ahead of the newest snapshot as it
 * arrives: that distance covers the snapshot's own delay as well as the
 * command's. A reset breaks the run of consecutive samples. */
static void follow(P2eNetGameClient *client, uint32_t next_tick)
{
    uint32_t ahead = client->input_tick - next_tick;
    uint32_t lead = P2E_NETGAME_LEAD_MIN;
    if (client->rtt_count == P2E_NETGAME_RTT_SAMPLES && client->rtt_ticks > P2E_NETGAME_LEAD_MIN)
        lead = client->rtt_ticks + (P2E_NETGAME_LEAD_MAX - P2E_NETGAME_RTT_MAX);
    if (client->have_snapshot) {
        /* Preserve the command clock through normal snapshot phase changes.
         * Bound the slack relative to the new target, including on a downshift. */
        if (ahead - lead <= P2E_NETGAME_LEAD_MIN + P2E_NETGAME_SNAPSHOT_TICKS) return;
        ++client->resyncs;
        client->history_count = 0;
    }
    client->input_tick = next_tick + lead;
}

static void sample_rtt(P2eNetGameClient *client, const P2eNetWindow *ack)
{
    uint32_t age, elapsed;
    unsigned i;
    if (!ack || !ack->valid) return;
    age = client->sent_next - 1u - ack->newest;
    if (age >= client->sent_count) return;
    /* Only the head avoids replaying older sends from the ACK mask. Forget it
     * and all earlier sends, so a repeated or reordered ACK cannot inflate RTT. */
    client->sent_count = (uint8_t)age;
    elapsed = client->local_tick - client->sent_at[ack->newest & (P2E_NETGAME_SEND_HISTORY - 1u)];
    if (elapsed > P2E_NETGAME_RTT_MAX) {
        ++client->rtt_limited;
        elapsed = P2E_NETGAME_RTT_MAX;
    }
    client->rtt_samples[client->rtt_cursor] = (uint8_t)elapsed;
    client->rtt_cursor = (uint8_t)((client->rtt_cursor + 1u) % P2E_NETGAME_RTT_SAMPLES);
    if (client->rtt_count < P2E_NETGAME_RTT_SAMPLES) ++client->rtt_count;
    /* A lost input or late snapshot can make a single elapsed sample high.
     * A bounded minimum rejects those spikes and lets a shorter RTT act now. */
    client->rtt_ticks = (uint8_t)elapsed;
    for (i = 0; i < client->rtt_count; ++i) {
        if (client->rtt_samples[i] < client->rtt_ticks) client->rtt_ticks = client->rtt_samples[i];
    }
}

int p2e_netgame_client_newer(P2eNetGameClient *client, uint32_t next_tick)
{
    if (client->have_snapshot) {
        const uint32_t newer = next_tick - client->next_tick;
        if (!newer || newer >= HALF) {
            ++client->stale;
            return 0;
        }
    }
    return 1;
}

void p2e_netgame_client_advance(P2eNetGameClient *client, uint32_t next_tick, const P2eNetWindow *ack)
{
    sample_rtt(client, ack);
    follow(client, next_tick);
    client->next_tick = next_tick;
    client->have_snapshot = 1;
    ++client->accepted;
}

int p2e_netgame_client_snapshot_acked(P2eNetGameClient *client, const P2eNetSnapshot *snapshot,
                                     const P2eNetWindow *ack)
{
    unsigned i;
    if (!client || !snapshot || client->status != P2E_NETGAME_RUNNING) return 0;
    if (!p2e_netgame_client_newer(client, snapshot->next_tick)) return 0;
    if (snapshot->scene_id != client->scene_id) {
        if (known_transition(client, snapshot)) client->status = P2E_NETGAME_SCENE_CHANGED;
        else ++client->mismatched;
        return 0;
    }
    for (i = 0; i < P2E_NETGAME_PLAYERS; ++i) {
        if (snapshot->actors[i].entity_id != client->actor_ids[i]) {
            ++client->mismatched;
            return 0;
        }
    }
    for (i = 0; i < P2E_NETGAME_PLAYERS; ++i) {
        client->position[i][0] = snapshot->actors[i].x;
        client->position[i][1] = snapshot->actors[i].y;
    }
    p2e_netgame_client_advance(client, snapshot->next_tick, ack);
    return 1;
}

int p2e_netgame_client_snapshot(P2eNetGameClient *client, const P2eNetSnapshot *snapshot)
{
    return p2e_netgame_client_snapshot_acked(client, snapshot, NULL);
}

int p2e_netgame_client_input(P2eNetGameClient *client, const P2eNetInputSample *held, P2eNetInput *input)
{
    P2eNetInput next = {0};
    unsigned i;
    if (!client || !held || !input || !client->have_snapshot || client->status != P2E_NETGAME_RUNNING)
        return 0;
    for (i = P2E_NET_INPUT_HISTORY - 1u; i > 0; --i) client->history[i] = client->history[i - 1u];
    client->history[0] = *held;
    if (client->history_count < P2E_NET_INPUT_HISTORY) ++client->history_count;
    next.newest_tick = client->input_tick++;
    next.view_lag = client->view_lag;
    next.count = client->history_count;
    for (i = 0; i < next.count; ++i) next.samples[i] = client->history[i];
    *input = next;
    return 1;
}

P2eNetAction p2e_netgame_client_send(P2eNetGameClient *client, P2eNetClient *session, uint64_t now_ms,
                                    const P2eNetInputSample *held, P2eNetSend send, void *context)
{
    P2eNetInput input;
    P2eNetAction result;
    uint32_t tick, sequence;
    if (!client || !session) return P2E_NET_IGNORED;
    tick = client->local_tick++;
    if (!p2e_netgame_client_input(client, held, &input)) return P2E_NET_IGNORED;
    sequence = session->next_sequence;
    result = p2e_net_client_send(session, now_ms, &input, send, context);
    if (result == P2E_NET_SENT) {
        if (sequence != client->sent_next) client->sent_count = 0;
        client->sent_at[sequence & (P2E_NETGAME_SEND_HISTORY - 1u)] = tick;
        client->sent_next = sequence + 1u;
        if (client->sent_count < P2E_NETGAME_SEND_HISTORY) ++client->sent_count;
    }
    return result;
}

int p2e_netgame_client_apply(const P2eNetGameClient *client, P2eWorld *world)
{
    unsigned i, k;
    if (!client || !world || !world->pak || !client->have_snapshot ||
        world->pak->entries[world->scene_entry].asset_id != client->scene_id) return 0;
    for (i = 0; i < P2E_NETGAME_PLAYERS; ++i) {
        uint32_t entity = client->entities[i];
        if (entity >= p2e_entity_count(world)) return 0;
        for (k = 0; k < 2; ++k) {
            float value = (float)client->position[i][k] / 256.0f;
            world->entities[entity].position[k] = value;
            world->matrices[entity].m[12 + k] = value;
        }
    }
    return 1;
}
