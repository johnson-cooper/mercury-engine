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
enum {
    ACTOR_BYTES = 16, VARS_AT = SNAPSHOT_PREFIX + P2E_NET_SNAPSHOT_ACTORS * ACTOR_BYTES,
    COUNT_AT = VARS_AT + P2E_NET_WORLD_VARS * 4, ENTITIES_AT = COUNT_AT + 1, ENTITY_BYTES = 18
};
/* The largest entity index a scene can have (P2E_MAX_ENTITIES), without
 * pulling the cooked format into the codec. */
#define ENTITY_LIMIT 2048u

static size_t world_size(unsigned count)
{
    return P2E_NET_HEADER_BYTES + ENTITIES_AT + (size_t)count * ENTITY_BYTES;
}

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
    if (!world->scene_id || world->count > P2E_NET_WORLD_ENTITIES) return 0;
    for (i = 0; i < P2E_NET_SNAPSHOT_ACTORS; ++i)
        if (world->actors[i].yaw == INT16_MIN || world->actors[i].pitch == INT16_MIN) return 0;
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

static int valid_fields(const P2eNetPacket *p)
{
    int established = p->kind == P2E_NET_ACK_ONLY || p->kind == P2E_NET_READY ||
                      p->kind == P2E_NET_INPUT || p->kind == P2E_NET_SNAPSHOT ||
                      p->kind == P2E_NET_WORLD_SNAPSHOT;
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
    return 1;
}

static void write_input(uint8_t *body, const P2eNetInput *input)
{
    unsigned i;
    write32(body, input->newest_tick);
    write32(body + 4, input->count);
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
    unsigned i, k;
    write32(body, world->next_tick);
    write64(body + 4, world->scene_id);
    for (i = 0; i < P2E_NET_SNAPSHOT_ACTORS; ++i) {
        const P2eNetWorldActor *actor = &world->actors[i];
        uint8_t *entry = body + SNAPSHOT_PREFIX + i * ACTOR_BYTES;
        for (k = 0; k < 3; ++k) write32(entry + 4 * k, (uint32_t)actor->position[k]);
        write16(entry + 12, (uint16_t)actor->yaw);
        write16(entry + 14, (uint16_t)actor->pitch);
    }
    for (i = 0; i < P2E_NET_WORLD_VARS; ++i) write32(body + VARS_AT + 4 * i, (uint32_t)world->var[i]);
    body[COUNT_AT] = world->count;
    for (i = 0; i < world->count; ++i) {
        const P2eNetWorldEntity *e = &world->entities[i];
        uint8_t *entry = body + ENTITIES_AT + i * ENTITY_BYTES;
        write16(entry, e->index);
        entry[2] = e->flags;
        entry[3] = 0;
        for (k = 0; k < 3; ++k) write16(entry + 4 + 2 * k, (uint16_t)e->position[k]);
        for (k = 0; k < 4; ++k) write16(entry + 10 + 2 * k, (uint16_t)e->rotation[k]);
    }
}

/* The count and the zero bytes are checked by the caller. */
static void read_world(P2eNetWorldSnapshot *world, const uint8_t *body)
{
    unsigned i, k;
    world->next_tick = read32(body);
    world->scene_id = read64(body + 4);
    for (i = 0; i < P2E_NET_SNAPSHOT_ACTORS; ++i) {
        P2eNetWorldActor *actor = &world->actors[i];
        const uint8_t *entry = body + SNAPSHOT_PREFIX + i * ACTOR_BYTES;
        for (k = 0; k < 3; ++k) actor->position[k] = signed32(entry + 4 * k);
        actor->yaw = signed16(entry + 12);
        actor->pitch = signed16(entry + 14);
    }
    for (i = 0; i < P2E_NET_WORLD_VARS; ++i) world->var[i] = signed32(body + VARS_AT + 4 * i);
    world->count = body[COUNT_AT];
    for (i = 0; i < world->count; ++i) {
        P2eNetWorldEntity *e = &world->entities[i];
        const uint8_t *entry = body + ENTITIES_AT + i * ENTITY_BYTES;
        e->index = read16(entry);
        e->flags = entry[2];
        for (k = 0; k < 3; ++k) e->position[k] = signed16(entry + 4 + 2 * k);
        for (k = 0; k < 4; ++k) e->rotation[k] = signed16(entry + 10 + 2 * k);
    }
}

size_t p2e_net_encode(const P2eNetPacket *p, uint8_t *data, size_t capacity)
{
    size_t length;
    uint8_t *body;
    if (!p || !data) return 0;
    if (p->kind == P2E_NET_WORLD_SNAPSHOT)
        length = p->game.world.count <= P2E_NET_WORLD_ENTITIES ? world_size(p->game.world.count) : 0;
    else
        length = packet_size(p->kind);
    if (!length || length > capacity || !valid_fields(p)) return 0;

    memcpy(data, "MERC", 4);
    data[4] = 1;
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
    }
    return length;
}

static void read_input(P2eNetInput *input, const uint8_t *body)
{
    unsigned i;
    input->newest_tick = read32(body);
    input->count = body[4];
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
    if (memcmp(data, "MERC", 4) || data[4] != 1 || data[5] != 0) return 0;
    p.kind = data[6];
    if (p.kind == P2E_NET_WORLD_SNAPSHOT) {
        const unsigned count = length >= world_size(0) ? data[P2E_NET_HEADER_BYTES + COUNT_AT] : 0;
        if (count > P2E_NET_WORLD_ENTITIES || length != world_size(count)) return 0;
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
        if (body[5] || body[6] || body[7]) return 0;
        read_input(&p.game.input, body);
    } else if (p.kind == P2E_NET_SNAPSHOT) {
        read_snapshot(&p.game.snapshot, body);
    } else if (p.kind == P2E_NET_WORLD_SNAPSHOT) {
        unsigned i;
        read_world(&p.game.world, body);
        for (i = 0; i < p.game.world.count; ++i)
            if (body[ENTITIES_AT + i * ENTITY_BYTES + 3]) return 0;
    }
    if (!valid_fields(&p)) return 0;
    *packet = p;
    return 1;
}
