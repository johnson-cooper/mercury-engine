#include "p2e/net.h"

#include <string.h>

static uint16_t read16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static int16_t signed16(const uint8_t *p)
{
    uint16_t value = read16(p);
    return (int16_t)(value <= INT16_MAX ? (int32_t)value : (int32_t)value - 65536);
}

static uint32_t read32(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t read64(const uint8_t *p)
{
    return read32(p) | ((uint64_t)read32(p + 4) << 32);
}

static int32_t signed32(const uint8_t *p)
{
    uint32_t value = read32(p);
    return value <= INT32_MAX ? (int32_t)value : -1 - (int32_t)(UINT32_MAX - value);
}

static void write16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void write32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static void write64(uint8_t *p, uint64_t value)
{
    write32(p, (uint32_t)value);
    write32(p + 4, (uint32_t)(value >> 32));
}

enum { INPUT_PREFIX = 8, SAMPLE_BYTES = 10, SNAPSHOT_PREFIX = 12, POSITION_BYTES = 16 };
/* WORLD_SNAPSHOT body: a prefix with both counts and the match block, the
 * actors, the variables, then the entities. */
enum {
    ACTOR_COUNT_AT = 12, COUNT_AT = 13, MATCH_AT = 14, WORLD_PREFIX = 18, ACTOR_BYTES = 24,
    VARS_BYTES = P2E_NET_WORLD_VARS * 4, ENTITY_BYTES = 18
};
/* The bits of P2E_NET_COORDINATE_MAX: a larger magnitude, an infinity or a NaN
 * compares above them without any floating point. */
#define COORDINATE_LIMIT UINT32_C(0x48000000)
/* The largest entity index a scene can have (P2E_MAX_ENTITIES), without
 * pulling the cooked format into the codec. */
#define ENTITY_LIMIT 2048u
/* PARTY_SNAPSHOT body: a fixed part with the counts, then the items, the quest
 * stages, the enabled bits and the moved entities. */
enum {
    PARTY_PREFIX = 196, PARTY_SOUNDS_AT = 32, PARTY_PLAYERS_AT = 40, PARTY_PLAYER_BYTES = 12,
    PARTY_EQUIPPED_AT = 64, PARTY_VARS_AT = 68, PARTY_MOVED_BYTES = 8
};
/* Sprite clips of the cooked format, which the codec does not include. */
#define PARTY_CLIPS 4u

static size_t party_size(unsigned entities, unsigned moved, unsigned items, unsigned quests)
{
    return P2E_NET_HEADER_BYTES + PARTY_PREFIX + (size_t)items + quests + (entities + 7u) / 8u +
           (size_t)moved * PARTY_MOVED_BYTES;
}

static size_t world_size(unsigned actors, unsigned count)
{
    return P2E_NET_HEADER_BYTES + WORLD_PREFIX + (size_t)actors * ACTOR_BYTES + VARS_BYTES +
           (size_t)count * ENTITY_BYTES;
}

static uint32_t float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static float from_bits(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static int coordinate(float value) { return (float_bits(value) & UINT32_C(0x7fffffff)) <= COORDINATE_LIMIT; }

/* Check the exact size for the kind before any body access. A world snapshot
 * has one size per entity count and is checked apart. */
static size_t packet_size(uint8_t kind)
{
    switch (kind) {
    case P2E_NET_HELLO: return P2E_NET_HEADER_BYTES + 16;
    case P2E_NET_WELCOME: return P2E_NET_HEADER_BYTES + 24;
    case P2E_NET_REJECT: return P2E_NET_HEADER_BYTES + 12;
    case P2E_NET_ACK_ONLY:
    case P2E_NET_READY: return P2E_NET_HEADER_BYTES;
    case P2E_NET_INPUT: return P2E_NET_HEADER_BYTES + INPUT_PREFIX + P2E_NET_INPUT_HISTORY * SAMPLE_BYTES;
    case P2E_NET_SNAPSHOT: return P2E_NET_HEADER_BYTES + SNAPSHOT_PREFIX + P2E_NET_SNAPSHOT_ACTORS * POSITION_BYTES;
    default: return 0;
    }
}

static int valid_input(const P2eNetInput *input)
{
    unsigned i;
    if (!input->count || input->count > P2E_NET_INPUT_HISTORY) return 0;
    for (i = 0; i < P2E_NET_INPUT_HISTORY; ++i) {
        const P2eNetInputSample *s = &input->samples[i];
        if (i >= input->count) {
            if (s->buttons || s->left_x || s->left_y || s->right_x || s->right_y) return 0;
        } else if ((s->buttons & ~0xfcf9u) || s->left_x == INT16_MIN || s->left_y == INT16_MIN ||
                   s->right_x == INT16_MIN || s->right_y == INT16_MIN) {
            return 0;
        }
    }
    return 1;
}

static int valid_snapshot(const P2eNetSnapshot *snapshot)
{
    uint64_t first = snapshot->actors[0].entity_id, second = snapshot->actors[1].entity_id;
    return snapshot->scene_id && first && second && first != second;
}

static int valid_world(const P2eNetWorldSnapshot *world)
{
    unsigned i, k;
    if (!world->scene_id || world->count > P2E_NET_WORLD_ENTITIES || !world->actor_count ||
        world->actor_count > P2E_NET_WORLD_ACTORS) return 0;
    if (world->match.state >= P2E_NETMATCH_STATES || world->match.seats > P2E_NETMATCH_SEATS || world->match.seated > 15u || world->match.ready > 15u ||
        (world->match.ready & ~world->match.seated)) return 0;
    for (i = 0; i < world->actor_count; ++i) {
        const P2eNetWorldActor *a = &world->actors[i];
        for (k = 0; k < 3; ++k)
            if (!coordinate(a->position[k])) return 0;
        if (!coordinate(a->rise) || a->yaw == INT16_MIN || a->pitch == INT16_MIN ||
            a->flags > (P2E_NET_ACTOR_GROUNDED | P2E_NET_ACTOR_ACTIVE) || (a->buttons & ~0xfcf9u)) return 0;
    }
    for (i = 0; i < world->count; ++i) {
        const P2eNetWorldEntity *e = &world->entities[i];
        int any = 0;
        if (e->index >= ENTITY_LIMIT || (i && e->index <= world->entities[i - 1].index) || e->flags > 1) return 0;
        for (k = 0; k < 4; ++k) {
            if (e->rotation[k] == INT16_MIN) return 0;
            any |= e->rotation[k];
        }
        if (!any) return 0;
    }
    return 1;
}


/* RACE_SNAPSHOT body: next tick, scene, car count, laps, the match block, then the cars. */
enum { RACE_CAR_COUNT_AT = 12, RACE_LAPS_AT = 13, RACE_MATCH_AT = 14, RACE_PREFIX = 18, RACE_CAR_BYTES = 48 };

static size_t race_size(unsigned cars) { return P2E_NET_HEADER_BYTES + RACE_PREFIX + (size_t)cars * RACE_CAR_BYTES; }

/* A heading is within a little more than +-pi. Comparisons with a NaN fail. */
static int heading(float yaw) { return yaw >= -3.2f && yaw <= 3.2f; }

/* A car past the count is all zero (the padding is not looked at). */
static int car_empty(const P2eNetRaceCar *c)
{
    return !c->position[0] && !c->position[1] && !c->position[2] && !c->velocity[0] && !c->velocity[1] &&
           !c->velocity[2] && !c->yaw && !c->up[0] && !c->up[1] && !c->up[2] && !c->lap && !c->checkpoint &&
           !c->place && !c->flags && !c->serial && !c->finish_steps && !c->race_steps;
}

static int valid_race(const P2eNetRace *race)
{
    unsigned i, k;
    if (!race->scene_id || !race->car_count || race->car_count > P2E_NET_RACE_CARS || !race->laps || race->laps > 99u)
        return 0;
    if (race->match.state >= P2E_NETMATCH_STATES || race->match.seats > P2E_NETMATCH_SEATS || race->match.seated > 15u ||
        race->match.ready > 15u || (race->match.ready & ~race->match.seated)) return 0;
    for (i = 0; i < P2E_NET_RACE_CARS; ++i) {
        const P2eNetRaceCar *c = &race->cars[i];
        if (i >= race->car_count) {
            if (!car_empty(c)) return 0;
            continue;
        }
        for (k = 0; k < 3; ++k)
            if (!coordinate(c->position[k]) || !coordinate(c->velocity[k]) || c->up[k] == INT16_MIN) return 0;
        if (!heading(c->yaw) || (c->flags & ~P2E_NET_CAR_FLAGS) || c->place > P2E_NET_RACE_CARS || c->checkpoint > 32u)
            return 0;
    }
    return 1;
}

static void write_race(uint8_t *body, const P2eNetRace *race)
{
    unsigned i, k;
    write32(body, race->next_tick);
    write64(body + 4, race->scene_id);
    body[RACE_CAR_COUNT_AT] = race->car_count;
    body[RACE_LAPS_AT] = race->laps;
    body[RACE_MATCH_AT] = (uint8_t)(race->match.state | race->match.seats << 4);
    body[RACE_MATCH_AT + 1] = (uint8_t)(race->match.seated | race->match.ready << 4);
    write16(body + RACE_MATCH_AT + 2, race->match.seconds);
    for (i = 0; i < race->car_count; ++i) {
        const P2eNetRaceCar *c = &race->cars[i];
        uint8_t *entry = body + RACE_PREFIX + i * RACE_CAR_BYTES;
        for (k = 0; k < 3; ++k) {
            write32(entry + 4 * k, float_bits(c->position[k]));
            write32(entry + 12 + 4 * k, float_bits(c->velocity[k]));
            write16(entry + 28 + 2 * k, (uint16_t)c->up[k]);
        }
        write32(entry + 24, float_bits(c->yaw));
        entry[34] = c->lap;
        entry[35] = c->checkpoint;
        entry[36] = c->place;
        entry[37] = c->flags;
        entry[38] = c->serial;
        entry[39] = 0;
        write32(entry + 40, c->finish_steps);
        write32(entry + 44, c->race_steps);
    }
}

static int read_race(P2eNetRace *race, const uint8_t *body)
{
    unsigned i, k;
    race->next_tick = read32(body);
    race->scene_id = read64(body + 4);
    race->car_count = body[RACE_CAR_COUNT_AT];
    race->laps = body[RACE_LAPS_AT];
    race->match.state = body[RACE_MATCH_AT] & 15u;
    race->match.seats = (uint8_t)(body[RACE_MATCH_AT] >> 4);
    race->match.seated = body[RACE_MATCH_AT + 1] & 15u;
    race->match.ready = (uint8_t)(body[RACE_MATCH_AT + 1] >> 4);
    race->match.seconds = read16(body + RACE_MATCH_AT + 2);
    for (i = 0; i < race->car_count; ++i) {
        P2eNetRaceCar *c = &race->cars[i];
        const uint8_t *entry = body + RACE_PREFIX + i * RACE_CAR_BYTES;
        for (k = 0; k < 3; ++k) {
            c->position[k] = from_bits(read32(entry + 4 * k));
            c->velocity[k] = from_bits(read32(entry + 12 + 4 * k));
            c->up[k] = signed16(entry + 28 + 2 * k);
        }
        c->yaw = from_bits(read32(entry + 24));
        c->lap = entry[34];
        c->checkpoint = entry[35];
        c->place = entry[36];
        c->flags = entry[37];
        c->serial = entry[38];
        if (entry[39]) return 0;
        c->finish_steps = read32(entry + 40);
        c->race_steps = read32(entry + 44);
    }
    return 1;
}

static int valid_party(const P2eNetParty *party)
{
    unsigned i;
    if (!party->scene_id || !party->entity_count || party->entity_count > P2E_NET_PARTY_ENTITIES ||
        party->moved_count > P2E_NET_PARTY_MOVED || party->item_count > P2E_NET_PARTY_ITEMS ||
        party->quest_count > P2E_NET_PARTY_QUESTS || party->sound_count > P2E_NET_PARTY_SOUNDS ||
        (!party->dialogue && party->node) ||
        (party->focus != P2E_NET_PARTY_NO_FOCUS && party->focus >= party->entity_count)) return 0;
    for (i = party->sound_count; i < P2E_NET_PARTY_SOUNDS; ++i)
        if (party->sounds[i]) return 0;
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i) {
        const P2eNetPartyPlayer *player = &party->players[i];
        if (player->clip >= PARTY_CLIPS ||
            player->flags > (P2E_NET_PARTY_HERE | P2E_NET_PARTY_FACE_LEFT)) return 0;
    }
    /* Nothing beyond the counts is set, so that what is sent is what was meant. */
    for (i = party->item_count; i < P2E_NET_PARTY_ITEMS; ++i)
        if (party->items[i]) return 0;
    for (i = party->quest_count; i < P2E_NET_PARTY_QUESTS; ++i)
        if (party->stages[i]) return 0;
    for (i = party->entity_count; i < P2E_NET_PARTY_ENTITIES; ++i)
        if (party->enabled[i / 8u] & (1u << (i % 8u))) return 0;
    for (i = 0; i < party->moved_count; ++i) {
        const P2eNetPartyMoved *m = &party->moved[i];
        if (m->entity >= party->entity_count || (i && m->entity <= party->moved[i - 1].entity) ||
            m->clip > PARTY_CLIPS) return 0;
    }
    return 1;
}

static void write_party(uint8_t *body, const P2eNetParty *party)
{
    uint8_t *at;
    unsigned i;
    memset(body, 0, PARTY_PREFIX);
    write32(body, party->next_tick);
    write64(body + 4, party->scene_id);
    write16(body + 12, party->entity_count);
    body[14] = party->moved_count;
    body[15] = party->item_count;
    body[16] = party->quest_count;
    body[17] = party->fade;
    write16(body + 18, party->dialogue);
    write16(body + 20, party->node);
    write16(body + 22, party->focus);
    memcpy(body + 24, party->highlight, 4);
    write16(body + 28, party->sound_newest);
    body[30] = party->sound_count;
    for (i = 0; i < P2E_NET_PARTY_SOUNDS; ++i) write16(body + PARTY_SOUNDS_AT + 2 * i, party->sounds[i]);
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i) {
        const P2eNetPartyPlayer *player = &party->players[i];
        uint8_t *entry = body + PARTY_PLAYERS_AT + i * PARTY_PLAYER_BYTES;
        write32(entry, (uint32_t)player->x);
        write32(entry + 4, (uint32_t)player->y);
        entry[8] = player->clip;
        entry[9] = player->flags;
    }
    memcpy(body + PARTY_EQUIPPED_AT, party->equipped, 3);
    for (i = 0; i < P2E_NET_PARTY_VARS; ++i) write32(body + PARTY_VARS_AT + 4 * i, (uint32_t)party->var[i]);
    at = body + PARTY_PREFIX;
    memcpy(at, party->items, party->item_count);
    at += party->item_count;
    memcpy(at, party->stages, party->quest_count);
    at += party->quest_count;
    memcpy(at, party->enabled, (party->entity_count + 7u) / 8u);
    at += (party->entity_count + 7u) / 8u;
    for (i = 0; i < party->moved_count; ++i, at += PARTY_MOVED_BYTES) {
        const P2eNetPartyMoved *m = &party->moved[i];
        write16(at, m->entity);
        write16(at + 2, (uint16_t)m->x);
        write16(at + 4, (uint16_t)m->y);
        at[6] = m->clip;
        at[7] = 0;
    }
}

/* The counts are checked against the length by the caller. */
static int read_party(P2eNetParty *party, const uint8_t *body)
{
    const uint8_t *at;
    unsigned i;
    party->next_tick = read32(body);
    party->scene_id = read64(body + 4);
    party->entity_count = read16(body + 12);
    party->moved_count = body[14];
    party->item_count = body[15];
    party->quest_count = body[16];
    party->fade = body[17];
    party->dialogue = read16(body + 18);
    party->node = read16(body + 20);
    party->focus = read16(body + 22);
    memcpy(party->highlight, body + 24, 4);
    party->sound_newest = read16(body + 28);
    party->sound_count = body[30];
    if (body[31] || body[PARTY_EQUIPPED_AT + 3]) return 0;
    for (i = 0; i < P2E_NET_PARTY_SOUNDS; ++i) party->sounds[i] = read16(body + PARTY_SOUNDS_AT + 2 * i);
    for (i = 0; i < P2E_NET_PARTY_PLAYERS; ++i) {
        P2eNetPartyPlayer *player = &party->players[i];
        const uint8_t *entry = body + PARTY_PLAYERS_AT + i * PARTY_PLAYER_BYTES;
        player->x = signed32(entry);
        player->y = signed32(entry + 4);
        player->clip = entry[8];
        player->flags = entry[9];
        if (entry[10] || entry[11]) return 0;
    }
    memcpy(party->equipped, body + PARTY_EQUIPPED_AT, 3);
    for (i = 0; i < P2E_NET_PARTY_VARS; ++i) party->var[i] = signed32(body + PARTY_VARS_AT + 4 * i);
    at = body + PARTY_PREFIX;
    memcpy(party->items, at, party->item_count);
    at += party->item_count;
    memcpy(party->stages, at, party->quest_count);
    at += party->quest_count;
    memcpy(party->enabled, at, (party->entity_count + 7u) / 8u);
    at += (party->entity_count + 7u) / 8u;
    for (i = 0; i < party->moved_count; ++i, at += PARTY_MOVED_BYTES) {
        P2eNetPartyMoved *m = &party->moved[i];
        m->entity = read16(at);
        m->x = signed16(at + 2);
        m->y = signed16(at + 4);
        m->clip = at[6];
        if (at[7]) return 0;
    }
    return 1;
}

static int valid_fields(const P2eNetPacket *p)
{
    int established = p->kind == P2E_NET_ACK_ONLY || p->kind == P2E_NET_READY ||
                      p->kind == P2E_NET_INPUT || p->kind == P2E_NET_SNAPSHOT ||
                      p->kind == P2E_NET_WORLD_SNAPSHOT || p->kind == P2E_NET_PARTY_SNAPSHOT ||
                      p->kind == P2E_NET_RACE_SNAPSHOT;
    if ((p->session != 0) != (established || p->kind == P2E_NET_WELCOME)) return 0;
    if (p->ack.valid > 1 || (!p->ack.valid && (p->ack.newest || p->ack.history))) return 0;
    if (p->kind == P2E_NET_ACK_ONLY && !p->ack.valid) return 0;
    if (!established && (p->sequence || p->ack.valid || !p->nonce)) return 0;
    if (established && (p->nonce || p->fingerprint)) return 0;
    if (p->kind == P2E_NET_REJECT) {
        if (p->fingerprint || (p->reason != P2E_NET_CONTENT_MISMATCH &&
                               p->reason != P2E_NET_CAPACITY_UNAVAILABLE)) return 0;
    } else if (p->reason) return 0;
    if (p->kind == P2E_NET_WELCOME)
        return p->player_slot < 16 && p->simulation_hz <= 60 &&
               p->snapshot_hz >= 1 && p->snapshot_hz <= p->simulation_hz;
    if (p->server_tick || p->player_slot || p->simulation_hz || p->snapshot_hz) return 0;
    if (p->kind == P2E_NET_INPUT) return valid_input(&p->game.input);
    if (p->kind == P2E_NET_SNAPSHOT) return valid_snapshot(&p->game.snapshot);
    if (p->kind == P2E_NET_WORLD_SNAPSHOT) return valid_world(&p->game.world);
    if (p->kind == P2E_NET_PARTY_SNAPSHOT) return valid_party(&p->game.party);
    if (p->kind == P2E_NET_RACE_SNAPSHOT) return valid_race(&p->game.race);
    return 1;
}

static void write_input(uint8_t *body, const P2eNetInput *input)
{
    unsigned i;
    write32(body, input->newest_tick);
    write32(body + 4, input->count);
    body[5] = input->view_lag;
    for (i = 0; i < P2E_NET_INPUT_HISTORY; ++i) {
        const P2eNetInputSample *s = &input->samples[i];
        uint8_t *sample = body + INPUT_PREFIX + i * SAMPLE_BYTES;
        write16(sample, s->buttons);
        write16(sample + 2, (uint16_t)s->left_x);
        write16(sample + 4, (uint16_t)s->left_y);
        write16(sample + 6, (uint16_t)s->right_x);
        write16(sample + 8, (uint16_t)s->right_y);
    }
}

static void write_snapshot(uint8_t *body, const P2eNetSnapshot *snapshot)
{
    unsigned i;
    write32(body, snapshot->next_tick);
    write64(body + 4, snapshot->scene_id);
    for (i = 0; i < P2E_NET_SNAPSHOT_ACTORS; ++i) {
        const P2eNetActorPosition *actor = &snapshot->actors[i];
        uint8_t *entry = body + SNAPSHOT_PREFIX + i * POSITION_BYTES;
        write64(entry, actor->entity_id);
        write32(entry + 8, (uint32_t)actor->x);
        write32(entry + 12, (uint32_t)actor->y);
    }
}

static void write_world(uint8_t *body, const P2eNetWorldSnapshot *world)
{
    uint8_t *vars = body + WORLD_PREFIX + (size_t)world->actor_count * ACTOR_BYTES;
    unsigned i, k;
    write32(body, world->next_tick);
    write64(body + 4, world->scene_id);
    body[ACTOR_COUNT_AT] = world->actor_count;
    body[COUNT_AT] = world->count;
    body[MATCH_AT] = (uint8_t)(world->match.state | world->match.seats << 4);
    body[MATCH_AT + 1] = (uint8_t)(world->match.seated | world->match.ready << 4);
    write16(body + MATCH_AT + 2, world->match.seconds);
    for (i = 0; i < world->actor_count; ++i) {
        const P2eNetWorldActor *actor = &world->actors[i];
        uint8_t *entry = body + WORLD_PREFIX + i * ACTOR_BYTES;
        for (k = 0; k < 3; ++k) write32(entry + 4 * k, float_bits(actor->position[k]));
        write32(entry + 12, float_bits(actor->rise));
        write16(entry + 16, (uint16_t)actor->yaw);
        write16(entry + 18, (uint16_t)actor->pitch);
        write16(entry + 20, actor->buttons);
        entry[22] = actor->flags;
        entry[23] = actor->serial;
    }
    for (i = 0; i < P2E_NET_WORLD_VARS; ++i) write32(vars + 4 * i, (uint32_t)world->var[i]);
    for (i = 0; i < world->count; ++i) {
        const P2eNetWorldEntity *e = &world->entities[i];
        uint8_t *entry = vars + VARS_BYTES + i * ENTITY_BYTES;
        write16(entry, e->index);
        entry[2] = e->flags;
        entry[3] = 0;
        for (k = 0; k < 3; ++k) write16(entry + 4 + 2 * k, (uint16_t)e->position[k]);
        for (k = 0; k < 4; ++k) write16(entry + 10 + 2 * k, (uint16_t)e->rotation[k]);
    }
}

/* The counts and the zero bytes are checked by the caller. */
static int read_world(P2eNetWorldSnapshot *world, const uint8_t *body)
{
    const uint8_t *vars;
    unsigned i, k;
    world->next_tick = read32(body);
    world->scene_id = read64(body + 4);
    world->actor_count = body[ACTOR_COUNT_AT];
    world->count = body[COUNT_AT];
    world->match.state = body[MATCH_AT] & 15u;
    world->match.seats = (uint8_t)(body[MATCH_AT] >> 4);
    world->match.seated = body[MATCH_AT + 1] & 15u;
    world->match.ready = (uint8_t)(body[MATCH_AT + 1] >> 4);
    world->match.seconds = read16(body + MATCH_AT + 2);
    for (i = 0; i < world->actor_count; ++i) {
        P2eNetWorldActor *actor = &world->actors[i];
        const uint8_t *entry = body + WORLD_PREFIX + i * ACTOR_BYTES;
        for (k = 0; k < 3; ++k) actor->position[k] = from_bits(read32(entry + 4 * k));
        actor->rise = from_bits(read32(entry + 12));
        actor->yaw = signed16(entry + 16);
        actor->pitch = signed16(entry + 18);
        actor->buttons = read16(entry + 20);
        actor->flags = entry[22];
        actor->serial = entry[23];
    }
    vars = body + WORLD_PREFIX + (size_t)world->actor_count * ACTOR_BYTES;
    for (i = 0; i < P2E_NET_WORLD_VARS; ++i) world->var[i] = signed32(vars + 4 * i);
    for (i = 0; i < world->count; ++i) {
        P2eNetWorldEntity *e = &world->entities[i];
        const uint8_t *entry = vars + VARS_BYTES + i * ENTITY_BYTES;
        e->index = read16(entry);
        e->flags = entry[2];
        if (entry[3]) return 0;
        for (k = 0; k < 3; ++k) e->position[k] = signed16(entry + 4 + 2 * k);
        for (k = 0; k < 4; ++k) e->rotation[k] = signed16(entry + 10 + 2 * k);
    }
    return 1;
}

size_t p2e_net_encode(const P2eNetPacket *p, uint8_t *data, size_t capacity)
{
    size_t length;
    uint8_t *body;
    if (!p || !data) return 0;
    if (p->kind == P2E_NET_WORLD_SNAPSHOT)
        length = p->game.world.count <= P2E_NET_WORLD_ENTITIES && p->game.world.actor_count <= P2E_NET_WORLD_ACTORS
                     ? world_size(p->game.world.actor_count, p->game.world.count) : 0;
    else if (p->kind == P2E_NET_RACE_SNAPSHOT)
        length = p->game.race.car_count && p->game.race.car_count <= P2E_NET_RACE_CARS ? race_size(p->game.race.car_count) : 0;
    else if (p->kind == P2E_NET_PARTY_SNAPSHOT) {
        const P2eNetParty *party = &p->game.party;
        length = party->entity_count <= P2E_NET_PARTY_ENTITIES && party->moved_count <= P2E_NET_PARTY_MOVED &&
                         party->item_count <= P2E_NET_PARTY_ITEMS && party->quest_count <= P2E_NET_PARTY_QUESTS
                     ? party_size(party->entity_count, party->moved_count, party->item_count, party->quest_count) : 0;
    } else
        length = packet_size(p->kind);
    if (!length || length > capacity || !valid_fields(p)) return 0;

    memcpy(data, "MERC", 4);
    data[4] = P2E_NET_VERSION;
    data[5] = 0;
    data[6] = p->kind;
    data[7] = p->ack.valid;
    write32(data + 8, p->session);
    write32(data + 12, p->sequence);
    write32(data + 16, p->ack.newest);
    write32(data + 20, p->ack.history);
    /* Low 16 bits are the body length, upper 16 are reserved zero. */
    write32(data + 24, (uint32_t)(length - P2E_NET_HEADER_BYTES));

    body = data + P2E_NET_HEADER_BYTES;
    if (p->kind == P2E_NET_HELLO || p->kind == P2E_NET_WELCOME) {
        write64(body, p->nonce);
        write64(body + 8, p->fingerprint);
        if (p->kind == P2E_NET_WELCOME) {
            write32(body + 16, p->server_tick);
            body[20] = p->player_slot;
            body[21] = p->simulation_hz;
            body[22] = p->snapshot_hz;
            body[23] = 0;
        }
    } else if (p->kind == P2E_NET_REJECT) {
        write64(body, p->nonce);
        write32(body + 8, p->reason); /* remaining three bytes reserved */
    } else if (p->kind == P2E_NET_INPUT) {
        write_input(body, &p->game.input);
    } else if (p->kind == P2E_NET_SNAPSHOT) {
        write_snapshot(body, &p->game.snapshot);
    } else if (p->kind == P2E_NET_WORLD_SNAPSHOT) {
        write_world(body, &p->game.world);
    } else if (p->kind == P2E_NET_PARTY_SNAPSHOT) {
        write_party(body, &p->game.party);
    } else if (p->kind == P2E_NET_RACE_SNAPSHOT) {
        write_race(body, &p->game.race);
    }
    return length;
}

static void read_input(P2eNetInput *input, const uint8_t *body)
{
    unsigned i;
    input->newest_tick = read32(body);
    input->count = body[4];
    input->view_lag = body[5];
    for (i = 0; i < P2E_NET_INPUT_HISTORY; ++i) {
        P2eNetInputSample *s = &input->samples[i];
        const uint8_t *sample = body + INPUT_PREFIX + i * SAMPLE_BYTES;
        s->buttons = read16(sample);
        s->left_x = signed16(sample + 2);
        s->left_y = signed16(sample + 4);
        s->right_x = signed16(sample + 6);
        s->right_y = signed16(sample + 8);
    }
}

static void read_snapshot(P2eNetSnapshot *snapshot, const uint8_t *body)
{
    unsigned i;
    snapshot->next_tick = read32(body);
    snapshot->scene_id = read64(body + 4);
    for (i = 0; i < P2E_NET_SNAPSHOT_ACTORS; ++i) {
        P2eNetActorPosition *actor = &snapshot->actors[i];
        const uint8_t *entry = body + SNAPSHOT_PREFIX + i * POSITION_BYTES;
        actor->entity_id = read64(entry);
        actor->x = signed32(entry + 8);
        actor->y = signed32(entry + 12);
    }
}

int p2e_net_decode(P2eNetPacket *packet, const uint8_t *data, size_t length)
{
    P2eNetPacket p = {0};
    const uint8_t *body;
    if (!packet || !data || length < P2E_NET_HEADER_BYTES || length > P2E_NET_MAX_BYTES) return 0;
    if (memcmp(data, "MERC", 4) || data[4] != P2E_NET_VERSION || data[5] != 0) return 0;
    p.kind = data[6];
    if (p.kind == P2E_NET_WORLD_SNAPSHOT) {
        unsigned actors, count;
        if (length < P2E_NET_HEADER_BYTES + WORLD_PREFIX) return 0;
        actors = data[P2E_NET_HEADER_BYTES + ACTOR_COUNT_AT];
        count = data[P2E_NET_HEADER_BYTES + COUNT_AT];
        if (!actors || actors > P2E_NET_WORLD_ACTORS || count > P2E_NET_WORLD_ENTITIES ||
            length != world_size(actors, count)) return 0;
    } else if (p.kind == P2E_NET_RACE_SNAPSHOT) {
        unsigned cars;
        if (length < P2E_NET_HEADER_BYTES + RACE_PREFIX) return 0;
        cars = data[P2E_NET_HEADER_BYTES + RACE_CAR_COUNT_AT];
        if (!cars || cars > P2E_NET_RACE_CARS || length != race_size(cars)) return 0;
    } else if (p.kind == P2E_NET_PARTY_SNAPSHOT) {
        const uint8_t *body_at = data + P2E_NET_HEADER_BYTES;
        unsigned entities, moved, items, quests;
        if (length < P2E_NET_HEADER_BYTES + PARTY_PREFIX) return 0;
        entities = read16(body_at + 12);
        moved = body_at[14];
        items = body_at[15];
        quests = body_at[16];
        if (entities > P2E_NET_PARTY_ENTITIES || moved > P2E_NET_PARTY_MOVED || items > P2E_NET_PARTY_ITEMS ||
            quests > P2E_NET_PARTY_QUESTS || length != party_size(entities, moved, items, quests)) return 0;
        /* The bits past the last entity are zero. */
        if (entities % 8u &&
            body_at[PARTY_PREFIX + items + quests + entities / 8u] >> (entities % 8u)) return 0;
    } else if (length != packet_size(p.kind)) {
        return 0;
    }
    if (read32(data + 24) != length - P2E_NET_HEADER_BYTES) return 0;
    p.ack.valid = data[7];
    p.session = read32(data + 8);
    p.sequence = read32(data + 12);
    p.ack.newest = read32(data + 16);
    p.ack.history = read32(data + 20);

    body = data + P2E_NET_HEADER_BYTES;
    if (p.kind == P2E_NET_HELLO || p.kind == P2E_NET_WELCOME) {
        p.nonce = read64(body);
        p.fingerprint = read64(body + 8);
        if (p.kind == P2E_NET_WELCOME) {
            p.server_tick = read32(body + 16);
            p.player_slot = body[20];
            p.simulation_hz = body[21];
            p.snapshot_hz = body[22];
            if (body[23]) return 0;
        }
    } else if (p.kind == P2E_NET_REJECT) {
        p.nonce = read64(body);
        p.reason = body[8];
        if (body[9] || body[10] || body[11]) return 0;
    } else if (p.kind == P2E_NET_INPUT) {
        if (body[6] || body[7]) return 0;
        read_input(&p.game.input, body);
    } else if (p.kind == P2E_NET_SNAPSHOT) {
        read_snapshot(&p.game.snapshot, body);
    } else if (p.kind == P2E_NET_WORLD_SNAPSHOT) {
        if (!read_world(&p.game.world, body)) return 0;
    } else if (p.kind == P2E_NET_RACE_SNAPSHOT) {
        if (!read_race(&p.game.race, body)) return 0;
    } else if (p.kind == P2E_NET_PARTY_SNAPSHOT) {
        if (!read_party(&p.game.party, body)) return 0;
    }
    if (!valid_fields(&p)) return 0;
    *packet = p;
    return 1;
}
