#include "p2e/loopback.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

/* Independent wire fixtures, starting with the protocol's golden HELLO. */
static const uint8_t hello[] = {
    0x4d,0x45,0x52,0x43, 2,0,1,0, 0,0,0,0, 0,0,0,0,
    0,0,0,0, 0,0,0,0, 16,0,0,0,
    0xef,0xcd,0xab,0x89,0x67,0x45,0x23,0x01, 0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11
};
static const uint8_t welcome[] = {
    0x4d,0x45,0x52,0x43, 2,0,2,0, 1,2,3,0x84, 0,0,0,0,
    0,0,0,0, 0,0,0,0, 24,0,0,0,
    0xef,0xcd,0xab,0x89,0x67,0x45,0x23,0x01, 0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11,
    4,3,2,0xf1, 15,60,30,0
};
static const uint8_t reject[] = {
    0x4d,0x45,0x52,0x43, 2,0,3,0, 0,0,0,0, 0,0,0,0,
    0,0,0,0, 0,0,0,0, 12,0,0,0,
    0xef,0xcd,0xab,0x89,0x67,0x45,0x23,0x01, 2,0,0,0
};
static const uint8_t ack[] = {
    0x4d,0x45,0x52,0x43, 2,0,4,1, 1,2,3,0x84, 9,8,7,0xf6,
    0x78,0x56,0x34,0x12, 1,0,0,0x80, 0,0,0,0
};
static const uint8_t ready[] = {
    0x4d,0x45,0x52,0x43, 2,0,5,0, 1,2,3,0x84, 0,0,0,0,
    0,0,0,0, 0,0,0,0, 0,0,0,0
};
static const uint8_t input[] = {
    0x4d,0x45,0x52,0x43, 2,0,6,1, 1,2,3,0x84, 2,0,0,0,
    1,0,0,0, 3,0,0,0, 48,0,0,0,
    1,0,0,0, 2,7,0,0,
    0x20,0x40, 1,0x80, 0xff,0x7f, 0xff,0xff, 0x34,0x12,
    0x09,0, 0,0, 1,0, 0xfe,0xff, 0,0,
    0,0, 0,0, 0,0, 0,0, 0,0,
    0,0, 0,0, 0,0, 0,0, 0,0
};
static const uint8_t snapshot[] = {
    0x4d,0x45,0x52,0x43, 2,0,7,0, 1,2,3,0x84, 3,0,0,0,
    0,0,0,0, 0,0,0,0, 44,0,0,0,
    0xff,0xff,0xff,0xff, 0xef,0xcd,0xab,0x89,0x67,0x45,0x23,0x01,
    1,0,0,0,0,0,0,0, 0,0,0,0x80, 0xff,0xff,0xff,0x7f,
    2,0,0,0,0,0,0,0, 0,0xff,0xff,0xff, 0x80,0,0,0
};

#define NONCE UINT64_C(0x0123456789abcdef)
#define FINGERPRINT UINT64_C(0x1122334455667788)
#define SESSION UINT32_C(0x84030201)

static const struct {
    const uint8_t *bytes;
    size_t size;
    P2eNetPacket packet;
} fixtures[] = {
    {hello, sizeof hello, {.kind = P2E_NET_HELLO, .nonce = NONCE, .fingerprint = FINGERPRINT}},
    {welcome, sizeof welcome, {.kind = P2E_NET_WELCOME, .session = SESSION,
        .nonce = NONCE, .fingerprint = FINGERPRINT, .server_tick = 0xf1020304,
        .player_slot = 15, .simulation_hz = 60, .snapshot_hz = 30}},
    {reject, sizeof reject, {.kind = P2E_NET_REJECT, .nonce = NONCE,
        .reason = P2E_NET_CAPACITY_UNAVAILABLE}},
    {ack, sizeof ack, {.kind = P2E_NET_ACK_ONLY, .session = SESSION, .sequence = 0xf6070809,
        .ack = {.valid = 1, .newest = 0x12345678, .history = 0x80000001}}},
    {ready, sizeof ready, {.kind = P2E_NET_READY, .session = SESSION}},
    {input, sizeof input, {.kind = P2E_NET_INPUT, .session = SESSION, .sequence = 2,
        .ack = {.valid = 1, .newest = 1, .history = 3},
        .game.input = {.newest_tick = 1, .count = 2, .view_lag = 7,
            .samples = {{0x4020, -32767, 32767, -1, 0x1234}, {0x0009, 0, 1, -2, 0}}}}},
    {snapshot, sizeof snapshot, {.kind = P2E_NET_SNAPSHOT, .session = SESSION, .sequence = 3,
        .game.snapshot = {.scene_id = NONCE, .next_tick = UINT32_MAX,
            .actors = {{1, INT32_MIN, INT32_MAX}, {2, -256, 128}}}}}
};
#define FIXTURES (sizeof fixtures / sizeof fixtures[0])

static void invalid_wire(const uint8_t *data, size_t length)
{
    P2eNetPacket result;
    uint8_t before[sizeof result];
    memset(&result, 0xa5, sizeof result);
    memcpy(before, &result, sizeof result);
    CHECK(!p2e_net_decode(&result, data, length));
    CHECK(!memcmp(before, &result, sizeof result));
}

static void invalid_packet(P2eNetPacket p)
{
    uint8_t data[P2E_NET_MAX_BYTES] = {0};
    static const uint8_t zero[P2E_NET_MAX_BYTES] = {0};
    CHECK(!p2e_net_encode(&p, data, sizeof data));
    CHECK(!memcmp(data, zero, sizeof data));
}

static void golden(void)
{
    size_t i, n;
    for (i = 0; i < FIXTURES; ++i) {
        uint8_t storage[sizeof input + 2], *data = storage + 1;
        uint8_t reference[sizeof storage];
        const P2eNetPacket *p = &fixtures[i].packet;
        size_t size = fixtures[i].size;
        P2eNetPacket result;

        memset(storage, 0xcc, sizeof storage);
        memcpy(reference, storage, sizeof storage);
        for (n = 0; n < size; ++n) {
            CHECK(!p2e_net_encode(p, data, n));
            CHECK(!memcmp(storage, reference, sizeof storage));
            /* Put each prefix at the end of storage for ASan. */
            if (n) memcpy(storage + sizeof storage - n, fixtures[i].bytes, n);
            invalid_wire(storage + sizeof storage - n, n);
            memset(storage, 0xcc, sizeof storage);
        }
        CHECK(p2e_net_encode(p, data, size) == size);
        memcpy(reference + 1, fixtures[i].bytes, size);
        CHECK(!memcmp(storage, reference, sizeof storage));
        CHECK(p2e_net_decode(&result, reference + 1, size));
        CHECK(result.kind == p->kind && result.session == p->session && result.sequence == p->sequence);
        CHECK(result.ack.valid == p->ack.valid && result.ack.newest == p->ack.newest &&
              result.ack.history == p->ack.history);
        if (result.kind == P2E_NET_ACK_ONLY) {
            CHECK(p2e_net_acked(&result.ack, 0x12345678u - 1u));
            CHECK(!p2e_net_acked(&result.ack, 0x12345678u - 2u));
            CHECK(p2e_net_acked(&result.ack, 0x12345678u - 32u));
        }
        CHECK(result.nonce == p->nonce && result.fingerprint == p->fingerprint);
        CHECK(result.server_tick == p->server_tick && result.player_slot == p->player_slot &&
              result.simulation_hz == p->simulation_hz && result.snapshot_hz == p->snapshot_hz &&
              result.reason == p->reason);
        CHECK(p2e_net_encode(&result, data, size) == size);
        CHECK(!memcmp(storage, reference, sizeof storage));
        invalid_wire(data, size + 1);
        ++data[24]; /* Even a self-consistent header cannot add a body byte. */
        invalid_wire(data, size + 1);
        if (size > P2E_NET_HEADER_BYTES) {
            data[24] -= 2;
            invalid_wire(data, size - 1);
        }
    }
}

static void rejection(void)
{
    uint8_t data[P2E_NET_MAX_BYTES + 1] = {0};
    P2eNetPacket p;
    size_t i;
    /* Change one field at a time. */
    static const struct { unsigned fixture, offset, value; } cases[] = {
        {0,0,0}, {0,4,1}, {0,4,3}, {0,5,1}, {0,6,0}, {0,6,8}, {0,7,2}, {3,7,129},
        {0,16,1}, {0,23,1}, {0,24,0}, {0,25,1}, {0,26,1}, {0,27,1},
        {0,8,1}, {2,11,1}, {1,48,16}, {1,49,0}, {1,49,61}, {1,50,0},
        {1,50,61}, {1,51,1}, {2,36,0}, {2,36,3}, {2,37,1}, {2,38,1},
        {2,39,1}, {4,16,1}, {4,20,1},
        {1,49,29}, /* Simulation at 29 Hz, snapshot stays at 30 Hz. */
        {5,32,0}, {5,32,5}, {5,34,1}, {5,35,1},
        {5,36,2}, {5,38,0}, {5,56,1}, {6,40,0}, {6,56,1}
    };
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        unsigned f = cases[i].fixture;
        memcpy(data, fixtures[f].bytes, fixtures[f].size);
        data[cases[i].offset] = (uint8_t)cases[i].value;
        invalid_wire(data, fixtures[f].size);
    }
    for (i = 0; i < FIXTURES; ++i) {
        size_t size = fixtures[i].size;
        p = fixtures[i].packet;
        memcpy(data, fixtures[i].bytes, size);
        if (p.session) {
            memset(data + 8, 0, 4);
            invalid_wire(data, size);
            p.session = 0;
            invalid_packet(p);
            p = fixtures[i].packet;
        }
        if (p.nonce) {
            memcpy(data, fixtures[i].bytes, size);
            data[7] = 1;
            invalid_wire(data, size);
            data[7] = 0;
            data[15] = 1;
            invalid_wire(data, size);
            data[15] = 0;
            memset(data + 28, 0, 8);
            invalid_wire(data, size);
            p.nonce = 0;
            invalid_packet(p);
        }
    }
    memcpy(data, ack, sizeof ack);
    data[7] = 0;
    memset(data + 16, 0, 8);
    invalid_wire(data, sizeof ack);
    invalid_wire(data, P2E_NET_MAX_BYTES);
    invalid_wire(data, sizeof data);
    invalid_wire(data, SIZE_MAX);
    invalid_wire(NULL, sizeof hello);
    CHECK(!p2e_net_decode(NULL, hello, sizeof hello));
    CHECK(!p2e_net_encode(NULL, data, sizeof data));
    CHECK(!p2e_net_encode(&fixtures[0].packet, NULL, sizeof data));

    p = fixtures[0].packet;
    p.session = 1;
    invalid_packet(p);
    p.session = 0;
    p.sequence = 1;
    invalid_packet(p);
    p.sequence = 0;
    p.ack.valid = 1;
    invalid_packet(p);
    p = fixtures[1].packet;
    p.snapshot_hz = 61;
    invalid_packet(p);
    p = fixtures[1].packet;
    p.simulation_hz = 29;
    invalid_packet(p);
    p = fixtures[2].packet;
    p.reason = 3;
    invalid_packet(p);
    p = fixtures[4].packet;
    p.ack.history = 1;
    invalid_packet(p);
    p.ack.history = 0;
    p.kind = P2E_NET_ACK_ONLY;
    invalid_packet(p);
    p.ack.valid = 2;
    invalid_packet(p);
    p.kind = 8;
    p.ack.valid = 0;
    invalid_packet(p);
    p = fixtures[5].packet;
    p.game.input.samples[1].right_y = INT16_MIN;
    invalid_packet(p);
    p = fixtures[6].packet;
    p.game.snapshot.scene_id = 0;
    invalid_packet(p);
}

static void window(void)
{
    P2eNetWindow w = {0};
    unsigned age;
    CHECK(!p2e_net_acked(&w, 0));
    CHECK(p2e_net_record(&w, UINT32_MAX) == P2E_NET_ACCEPTED);
    CHECK(w.valid && w.newest == UINT32_MAX && !w.history);
    CHECK(p2e_net_record(&w, 0) == P2E_NET_ACCEPTED);
    CHECK(p2e_net_acked(&w, 0) && p2e_net_acked(&w, UINT32_MAX));
    CHECK(p2e_net_record(&w, 31) == P2E_NET_ACCEPTED);
    CHECK(w.history == 0xc0000000);
    CHECK(p2e_net_acked(&w, UINT32_MAX) && !p2e_net_acked(&w, 30));
    CHECK(p2e_net_record(&w, UINT32_MAX) == P2E_NET_DUPLICATE);
    CHECK(p2e_net_record(&w, UINT32_MAX - 1) == P2E_NET_STALE);
    CHECK(p2e_net_record(&w, 0x8000001f) == P2E_NET_AMBIGUOUS);
    CHECK(w.valid && w.newest == 31 && w.history == 0xc0000000);
    CHECK(p2e_net_record(&w, 63) == P2E_NET_ACCEPTED);
    CHECK(w.history == 0x80000000 && p2e_net_acked(&w, 31));
    CHECK(p2e_net_record(&w, 96) == P2E_NET_ACCEPTED);
    CHECK(w.history == 0 && !p2e_net_acked(&w, 63));
    CHECK(p2e_net_record(&w, 96 + 0x7fffffffu) == P2E_NET_ACCEPTED);
    CHECK(w.newest == 96 + 0x7fffffffu && !w.history);

    w.newest = 0;
    for (age = 32; age > 0; --age) {
        uint32_t seq = 0u - age;
        CHECK(!p2e_net_acked(&w, seq));
        CHECK(p2e_net_record(&w, seq) == P2E_NET_ACCEPTED);
        CHECK(w.newest == 0 && w.history == (UINT32_MAX << (age - 1)));
        CHECK(p2e_net_acked(&w, seq));
        CHECK(p2e_net_record(&w, seq) == P2E_NET_DUPLICATE);
    }
    CHECK(p2e_net_record(&w, 0) == P2E_NET_DUPLICATE);
    CHECK(p2e_net_record(&w, 0u - 33) == P2E_NET_STALE);
    CHECK(p2e_net_record(&w, 0x80000001) == P2E_NET_STALE);
    CHECK(p2e_net_record(&w, 0x80000000) == P2E_NET_AMBIGUOUS);
    CHECK(w.valid && w.newest == 0 && w.history == UINT32_MAX);
    CHECK(!p2e_net_acked(&w, 1) && !p2e_net_acked(&w, 0u - 33) && !p2e_net_acked(&w, 0x80000000));
}

static void queues(void)
{
    P2eNetLoopback link = {0};
    P2eNetQueue *q = &link.to_server;
    uint8_t data[P2E_NET_MAX_BYTES + 1] = {0};
    size_t n = 0;
    unsigned i;
    CHECK(p2e_net_receive(q, data, sizeof data, &n) == P2E_NET_EMPTY);
    CHECK(p2e_net_send(q, NULL, 1) == P2E_NET_INVALID);
    CHECK(p2e_net_send(q, data, 0) == P2E_NET_INVALID);
    memset(data, 0x55, sizeof data);
    CHECK(p2e_net_send(q, data, P2E_NET_MAX_BYTES) == P2E_NET_OK);
    CHECK(p2e_net_send(q, data, sizeof data) == P2E_NET_TOO_LARGE);
    for (i = 1; i < P2E_NET_QUEUE_SLOTS; ++i) {
        data[0] = (uint8_t)i;
        CHECK(p2e_net_send(q, data, 1) == P2E_NET_OK);
    }
    CHECK(p2e_net_send(q, ready, sizeof ready) == P2E_NET_FULL);
    CHECK(p2e_net_send(&link.to_client, ready, sizeof ready) == P2E_NET_OK);
    memset(data, 0, sizeof data);
    CHECK(p2e_net_receive(q, data, P2E_NET_MAX_BYTES - 1, &n) == P2E_NET_SHORT_BUFFER);
    CHECK(n == P2E_NET_MAX_BYTES && !data[0] && !data[n - 1]);
    CHECK(p2e_net_send(q, data, 1) == P2E_NET_FULL);
    CHECK(p2e_net_receive(q, data, P2E_NET_MAX_BYTES, &n) == P2E_NET_OK);
    CHECK(n == P2E_NET_MAX_BYTES && !data[n]);
    for (i = 0; i < n; ++i) CHECK(data[i] == 0x55);
    /* Keep the queue full across three wraps, then drain in order. */
    for (i = 1; i < 4 * P2E_NET_QUEUE_SLOTS; ++i) {
        if (i <= 3 * P2E_NET_QUEUE_SLOTS) {
            data[0] = (uint8_t)(i + P2E_NET_QUEUE_SLOTS - 1);
            CHECK(p2e_net_send(q, data, 1) == P2E_NET_OK);
        }
        CHECK(p2e_net_receive(q, data, 1, &n) == P2E_NET_OK);
        CHECK(n == 1 && data[0] == i);
    }
    CHECK(p2e_net_receive(q, data, 1, &n) == P2E_NET_EMPTY);
    CHECK(p2e_net_receive(&link.to_client, data, sizeof data, &n) == P2E_NET_OK);
    CHECK(n == sizeof ready && !memcmp(data, ready, n));
}

static P2eNetPacket transfer(P2eNetQueue *direction, P2eNetPacket packet)
{
    uint8_t data[P2E_NET_MAX_BYTES];
    P2eNetPacket received;
    size_t n = p2e_net_encode(&packet, data, sizeof data);
    size_t bytes;
    CHECK(n && p2e_net_send(direction, data, n) == P2E_NET_OK);
    CHECK(p2e_net_receive(direction, data, sizeof data, &bytes) == P2E_NET_OK);
    CHECK(bytes == n && p2e_net_decode(&received, data, bytes));
    return received;
}

static void exchange(void)
{
    P2eNetLoopback link = {0};
    P2eNetWindow server = {0}, client = {0};
    P2eNetPacket p = {.kind = P2E_NET_HELLO, .nonce = NONCE};
    P2eNetPacket reply = {.kind = P2E_NET_WELCOME, .session = SESSION,
                          .simulation_hz = 1, .snapshot_hz = 1};
    P2eNetPacket start = {.kind = P2E_NET_READY};
    P2eNetPacket receipt = {.kind = P2E_NET_ACK_ONLY};
    P2eNetPacket denied = {.kind = P2E_NET_REJECT, .nonce = NONCE,
                           .reason = P2E_NET_CONTENT_MISMATCH};
    p = transfer(&link.to_server, p);
    CHECK(p.kind == P2E_NET_HELLO && p.nonce == NONCE && p.fingerprint == 0);
    reply.nonce = p.nonce;
    reply.fingerprint = p.fingerprint;
    p = transfer(&link.to_client, reply);
    CHECK(p.kind == P2E_NET_WELCOME && p.nonce == NONCE && p.fingerprint == 0);
    start.session = p.session;
    p = transfer(&link.to_server, start);
    CHECK(p.kind == P2E_NET_READY && p.session == SESSION && !p.ack.valid);
    CHECK(p2e_net_record(&server, p.sequence) == P2E_NET_ACCEPTED);
    receipt.session = p.session;
    receipt.ack = server;
    p = transfer(&link.to_client, receipt);
    CHECK(p.kind == P2E_NET_ACK_ONLY && p.session == SESSION && p2e_net_acked(&p.ack, 0));
    CHECK(p2e_net_record(&client, p.sequence) == P2E_NET_ACCEPTED);
    start.sequence = 1;
    start.ack = client;
    p = transfer(&link.to_server, start);
    CHECK(p2e_net_acked(&p.ack, 0) && p2e_net_record(&server, p.sequence) == P2E_NET_ACCEPTED);
    CHECK(transfer(&link.to_client, denied).reason == P2E_NET_CONTENT_MISMATCH);
}

static uint32_t random_word(uint32_t *seed)
{
    uint32_t x = *seed;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *seed = x;
    return x;
}

static void fuzz(void)
{
    uint32_t seed = 0x6d657263;
    uint8_t data[P2E_NET_MAX_BYTES + 1], encoded[P2E_NET_MAX_BYTES];
    unsigned i, accepted = 0;
    for (i = 0; i < 100000; ++i) {
        size_t n, j;
        P2eNetPacket p;
        if (i % 4 == 0) {
            n = random_word(&seed) % (sizeof data + 1);
            for (j = 0; j < n; ++j) data[j] = (uint8_t)random_word(&seed);
        } else {
            size_t f = random_word(&seed) % FIXTURES;
            n = fixtures[f].size;
            memcpy(data, fixtures[f].bytes, n);
            for (j = 0; j < i % 4; ++j) {
                size_t at = random_word(&seed) % n;
                data[at] ^= (uint8_t)(1u << (random_word(&seed) % 8));
            }
        }
        if (p2e_net_decode(&p, data, n)) {
            CHECK(p2e_net_encode(&p, encoded, sizeof encoded) == n);
            CHECK(!memcmp(data, encoded, n));
            ++accepted;
        }
    }
    CHECK(accepted > 0 && accepted < 100000);
    printf("fuzz seed 0x6d657263: %u accepted, %u rejected\n", accepted, 100000 - accepted);
}

/* WORLD_SNAPSHOT, written from the offsets of the wire document: two actors, a match
 * block, two variables, one entity, everything else zero. */
#define WORLD_SIZE 304u
#define WORLD_EMPTY 286u /* two actors and no entity */
static const uint8_t world_bytes[WORLD_SIZE] = {
    0x4d,0x45,0x52,0x43, 2,0,8,1, 1,2,3,0x84, 5,0,0,0, 4,0,0,0, 1,0,0,0, 0x14,0x01,0,0,
    [28] = 0x10,0x20,0x30,0x40,
    [32] = 0xef,0xcd,0xab,0x89,0x67,0x45,0x23,0x01,
    /* two actors, one entry; the match is in its ready check: state 1 of 3 seats, 0 1 2 seated and 0 2 ready, 258 s */
    [40] = 2, 1, 0x31, 0x57, 0x02,0x01,
    /* actor 0: (1, 1.5, -2), rising -3, yaw pi, pitch -pi, up and cross, both flags, serial 7 */
    [46] = 0,0,0x80,0x3f, 0,0,0xc0,0x3f, 0,0,0,0xc0, 0,0,0x40,0xc0, 0xff,0x7f, 0x01,0x80, 0x10,0x40, 3, 7,
    /* actor 1: the coordinate limits and 1/256 */
    [70] = 0,0,0,0x48, 0,0,0,0xc8, 0,0,0x80,0x3b, 0,0,0,0, 0x02,0x80, 0x00,0x40, 0,0, 0, 255,
    [94] = 7,0,0,0,
    [282] = 0xfe,0xff,0xff,0xff,
    [286] = 0xff,0x07, 1, 0, 0x40,0x00, 0xc0,0xff, 0xff,0x7f, 0,0, 0xff,0x7f, 0,0, 0x01,0x80
};

static P2eNetPacket world_packet(void)
{
    P2eNetPacket p;
    memset(&p, 0, sizeof p);
    p.kind = P2E_NET_WORLD_SNAPSHOT;
    p.session = SESSION;
    p.sequence = 5;
    p.ack.valid = 1;
    p.ack.newest = 4;
    p.ack.history = 1;
    p.game.world.next_tick = 0x40302010;
    p.game.world.scene_id = NONCE;
    p.game.world.actor_count = 2;
    p.game.world.match = (P2eNetMatchInfo){P2E_NETMATCH_READY, 7, 5, 3, 258};
    p.game.world.actors[0] = (P2eNetWorldActor){{1.0f, 1.5f, -2.0f}, -3.0f, 32767, -32767, 0x4010,
                                                P2E_NET_ACTOR_GROUNDED | P2E_NET_ACTOR_ACTIVE, 7};
    p.game.world.actors[1] = (P2eNetWorldActor){{P2E_NET_COORDINATE_MAX, -P2E_NET_COORDINATE_MAX, 0.00390625f},
                                                0.0f, -32766, 16384, 0, 0, 255};
    p.game.world.var[0] = 7;
    p.game.world.var[47] = -2;
    p.game.world.count = 1;
    p.game.world.entities[0] = (P2eNetWorldEntity){2047, 1, {64, -64, 32767}, {0, 32767, 0, -32767}};
    return p;
}

static int same_world(const P2eNetWorldSnapshot *a, const P2eNetWorldSnapshot *b)
{
    unsigned i, k;
    if (a->scene_id != b->scene_id || a->next_tick != b->next_tick || a->count != b->count ||
        a->actor_count != b->actor_count || a->match.state != b->match.state || a->match.seated != b->match.seated ||
        a->match.ready != b->match.ready || a->match.seats != b->match.seats || a->match.seconds != b->match.seconds) return 0;
    for (i = 0; i < a->actor_count; ++i) {
        const P2eNetWorldActor *x = &a->actors[i], *y = &b->actors[i];
        for (k = 0; k < 3; ++k)
            if (x->position[k] != y->position[k]) return 0;
        if (x->rise != y->rise || x->yaw != y->yaw || x->pitch != y->pitch || x->buttons != y->buttons ||
            x->flags != y->flags || x->serial != y->serial) return 0;
    }
    for (i = 0; i < P2E_NET_WORLD_VARS; ++i)
        if (a->var[i] != b->var[i]) return 0;
    for (i = 0; i < a->count; ++i) {
        const P2eNetWorldEntity *x = &a->entities[i], *y = &b->entities[i];
        if (x->index != y->index || x->flags != y->flags) return 0;
        for (k = 0; k < 3; ++k)
            if (x->position[k] != y->position[k]) return 0;
        for (k = 0; k < 4; ++k)
            if (x->rotation[k] != y->rotation[k]) return 0;
    }
    return 1;
}

static void world_snapshot(void)
{
    uint8_t data[P2E_NET_MAX_BYTES + 1], buffer[P2E_NET_MAX_BYTES];
    P2eNetPacket p = world_packet(), result;
    size_t n, size;
    unsigned i, actors;

    CHECK(p2e_net_encode(&p, data, sizeof data) == WORLD_SIZE);
    CHECK(!memcmp(data, world_bytes, WORLD_SIZE));
    CHECK(p2e_net_decode(&result, world_bytes, WORLD_SIZE));
    CHECK(result.kind == P2E_NET_WORLD_SNAPSHOT && result.session == SESSION && result.sequence == 5);
    CHECK(result.ack.valid == 1 && result.ack.newest == 4 && result.ack.history == 1);
    CHECK(same_world(&result.game.world, &p.game.world));

    /* Every truncation, one byte too many, and too little room. */
    for (n = 0; n < WORLD_SIZE; ++n) {
        memcpy(buffer + sizeof buffer - n, world_bytes, n);
        invalid_wire(buffer + sizeof buffer - n, n);
        CHECK(!p2e_net_encode(&p, data, n));
    }
    memcpy(data, world_bytes, WORLD_SIZE);
    data[WORLD_SIZE] = 0;
    invalid_wire(data, WORLD_SIZE + 1u);
    ++data[24];
    invalid_wire(data, WORLD_SIZE + 1u);

    /* One damaged field at a time. */
    {
        static const struct { unsigned offset, value; } cases[] = {
            {4, 1},    /* the old version */
            {8, 0},    /* session */
            {24, 0x11}, /* body length */
            {26, 1},   /* reserved */
            {40, 0}, {40, 1}, {40, 3}, {40, 5}, /* actor count and length disagree */
            {41, 0}, {41, 2}, {41, 49}, {41, 255}, /* entry count and length disagree */
            {42, 5}, {42, 0x3f}, {42, 0x51}, /* a match state that does not exist, and more than four seats */
            {43, 0x10}, {43, 0xf0}, {43, 0x83}, /* ready without being seated */
            {63, 0x80}, {65, 0x80}, /* actor 0 yaw and pitch of -32768 */
            {67, 0x01}, /* a button the protocol does not carry */
            {68, 4},   /* actor flags */
            {287, 0x08}, /* entity index 2303, past any scene */
            {288, 2}, {288, 0x80}, /* flags */
            {289, 1}, /* reserved */
        };
        for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            memcpy(data, world_bytes, WORLD_SIZE);
            data[cases[i].offset] = (uint8_t)cases[i].value;
            if (cases[i].offset == 8) memset(data + 8, 0, 4);
            if (cases[i].offset == 63) data[62] = 0;
            if (cases[i].offset == 65) data[64] = 0;
            invalid_wire(data, WORLD_SIZE);
        }
        memcpy(data, world_bytes, WORLD_SIZE);
        memset(data + 32, 0, 8); /* no scene */
        invalid_wire(data, WORLD_SIZE);
        memcpy(data, world_bytes, WORLD_SIZE);
        memset(data + 296, 0, 8); /* a rotation of nothing */
        invalid_wire(data, WORLD_SIZE);
        memcpy(data, world_bytes, WORLD_SIZE);
        data[296] = 0; data[297] = 0x80; /* a component of -32768 */
        invalid_wire(data, WORLD_SIZE);
        {
            /* A position or speed that is not a number, or out of range. */
            static const uint8_t bad[][4] = {
                {0, 0, 0x80, 0x7f}, {0, 0, 0x80, 0xff}, {0, 0, 0xc0, 0x7f}, {1, 0, 0, 0x48}, {1, 0, 0, 0xc8}
            };
            static const unsigned at[] = {46, 50, 54, 58, 70};
            unsigned j;
            for (i = 0; i < sizeof bad / sizeof bad[0]; ++i)
                for (j = 0; j < sizeof at / sizeof at[0]; ++j) {
                    memcpy(data, world_bytes, WORLD_SIZE);
                    memcpy(data + at[j], bad[i], 4);
                    invalid_wire(data, WORLD_SIZE);
                }
        }
    }

    /* Bounds of the counts and the order of the entries. */
    p = world_packet();
    p.game.world.count = 0;
    size = p2e_net_encode(&p, data, sizeof data);
    CHECK(size == WORLD_EMPTY && p2e_net_decode(&result, data, size) && result.game.world.count == 0);
    for (actors = 1; actors <= P2E_NET_WORLD_ACTORS; ++actors) {
        p = world_packet();
        p.game.world.actor_count = (uint8_t)actors;
        for (i = 1; i < actors; ++i) p.game.world.actors[i] = p.game.world.actors[0];
        p.game.world.count = P2E_NET_WORLD_ENTITIES;
        for (i = 0; i < P2E_NET_WORLD_ENTITIES; ++i) {
            p.game.world.entities[i] = world_packet().game.world.entities[0];
            p.game.world.entities[i].index = (uint16_t)(i * 2u);
        }
        size = p2e_net_encode(&p, data, sizeof data);
        CHECK(size == 238u + 24u * actors + 18u * P2E_NET_WORLD_ENTITIES && size <= P2E_NET_MAX_BYTES);
        CHECK(p2e_net_decode(&result, data, size) && same_world(&result.game.world, &p.game.world));
    }
    CHECK(size == 1198); /* the largest message there is */
    data[size - 18u * P2E_NET_WORLD_ENTITIES + 18] = 0; /* the second entry's index no longer rises */
    invalid_wire(data, size);
    p.game.world.entities[1].index = 0;
    invalid_packet(p);
    p.game.world.entities[1].index = 2;
    p.game.world.count = P2E_NET_WORLD_ENTITIES + 1;
    invalid_packet(p);
    p = world_packet();
    p.game.world.actor_count = 0;
    invalid_packet(p);
    p = world_packet();
    p.game.world.actor_count = P2E_NET_WORLD_ACTORS + 1;
    invalid_packet(p);
    p = world_packet();
    p.game.world.match.state = P2E_NETMATCH_STATES;
    invalid_packet(p);
    p = world_packet();
    p.game.world.match.seats = 5;
    invalid_packet(p);
    p = world_packet();
    p.game.world.match.seated = 16;
    invalid_packet(p);
    p = world_packet();
    p.game.world.match.ready = 8; /* not seated */
    invalid_packet(p);
    p = world_packet();
    p.game.world.entities[0].index = 2048;
    invalid_packet(p);
    p = world_packet();
    p.game.world.entities[0].flags = 2;
    invalid_packet(p);
    p = world_packet();
    memset(p.game.world.entities[0].rotation, 0, sizeof p.game.world.entities[0].rotation);
    invalid_packet(p);
    p = world_packet();
    p.game.world.entities[0].rotation[3] = INT16_MIN;
    invalid_packet(p);
    p = world_packet();
    p.game.world.actors[1].yaw = INT16_MIN;
    invalid_packet(p);
    p = world_packet();
    p.game.world.actors[1].position[2] = P2E_NET_COORDINATE_MAX * 2.0f;
    invalid_packet(p);
    p = world_packet();
    p.game.world.scene_id = 0;
    invalid_packet(p);
    p = world_packet();
    p.session = 0;
    invalid_packet(p);

    /* Random damage never gets through as anything but a canonical message. */
    {
        uint32_t seed = 0x776f726c;
        unsigned accepted = 0;
        for (i = 0; i < 20000; ++i) {
            unsigned j;
            memcpy(data, world_bytes, WORLD_SIZE);
            for (j = 0; j < 1u + i % 4u; ++j) data[random_word(&seed) % WORLD_SIZE] ^= (uint8_t)(1u << (random_word(&seed) % 8));
            if (p2e_net_decode(&result, data, WORLD_SIZE)) {
                CHECK(p2e_net_encode(&result, buffer, sizeof buffer) == WORLD_SIZE);
                CHECK(!memcmp(data, buffer, WORLD_SIZE));
                ++accepted;
            }
        }
        CHECK(accepted > 0 && accepted < 20000);
    }
}

/* PARTY_SNAPSHOT, written from the offsets of the wire document: ten entities,
 * two of them moved, two items, one quest. */
#define PARTY_SIZE 245u
static const uint8_t party_bytes[PARTY_SIZE] = {
    0x4d,0x45,0x52,0x43, 2,0,9,1, 1,2,3,0x84, 5,0,0,0, 4,0,0,0, 1,0,0,0, 217,0,0,0,
    [28] = 0x10,0x20,0x30,0x40,
    [32] = 0xef,0xcd,0xab,0x89,0x67,0x45,0x23,0x01,
    [40] = 10,0, 2, 2, 1, 128, 3,0, 5,0, 7,0,
    [52] = 255,196,72,255, 0x02,0x01, 2, 0, 9,0, 0x2c,0x01,
    /* player 1 at (400, 272), running and here; player 2 at (-1, 1/256), here and facing left */
    [68] = 0x00,0x90,0x01,0x00, 0x00,0x10,0x01,0x00, 1, 1,
    [80] = 0x00,0xff,0xff,0xff, 0x01,0,0,0, 0, 3,
    [92] = 2,4,0,0,
    [96] = 7,0,0,0,
    [220] = 0xfe,0xff,0xff,0xff,
    [224] = 1,6, 255, 0x01,0x02,
    [229] = 3,0, 0xfc,0xff, 0x40,0x06, 0, 0,
    [237] = 9,0, 0xff,0x7f, 0x00,0x80, 4, 0
};

static P2eNetPacket party_packet(void)
{
    P2eNetPacket p;
    memset(&p, 0, sizeof p);
    p.kind = P2E_NET_PARTY_SNAPSHOT;
    p.session = SESSION;
    p.sequence = 5;
    p.ack.valid = 1;
    p.ack.newest = 4;
    p.ack.history = 1;
    p.game.party.next_tick = 0x40302010;
    p.game.party.scene_id = NONCE;
    p.game.party.entity_count = 10;
    p.game.party.moved_count = 2;
    p.game.party.item_count = 2;
    p.game.party.quest_count = 1;
    p.game.party.fade = 128;
    p.game.party.dialogue = 3;
    p.game.party.node = 5;
    p.game.party.focus = 7;
    p.game.party.highlight[0] = 255;
    p.game.party.highlight[1] = 196;
    p.game.party.highlight[2] = 72;
    p.game.party.highlight[3] = 255;
    p.game.party.sound_newest = 0x0102;
    p.game.party.sound_count = 2;
    p.game.party.sounds[0] = 9;
    p.game.party.sounds[1] = 300;
    p.game.party.players[0] = (P2eNetPartyPlayer){400 * 256, 272 * 256, 1, P2E_NET_PARTY_HERE};
    p.game.party.players[1] = (P2eNetPartyPlayer){-256, 1, 0, P2E_NET_PARTY_HERE | P2E_NET_PARTY_FACE_LEFT};
    p.game.party.equipped[0] = 2;
    p.game.party.equipped[1] = 4;
    p.game.party.var[0] = 7;
    p.game.party.var[31] = -2;
    p.game.party.items[0] = 1;
    p.game.party.items[1] = 6;
    p.game.party.stages[0] = 255;
    p.game.party.enabled[0] = 0x01;
    p.game.party.enabled[1] = 0x02;
    p.game.party.moved[0] = (P2eNetPartyMoved){3, -4, 1600, 0};
    p.game.party.moved[1] = (P2eNetPartyMoved){9, 32767, -32768, 4};
    return p;
}

static void party_snapshot(void)
{
    static const struct { unsigned offset, value; } cases[] = {
        {4, 1},              /* the old version */
        {8, 0},              /* session */
        {24, 216},           /* body length */
        {26, 1},             /* reserved */
        {40, 0},             /* no entities */
        {41, 3},             /* more entities than a scene may have */
        {42, 1}, {42, 3}, {43, 1}, {43, 3}, {44, 0}, /* counts and length disagree */
        {46, 0},             /* a node with no conversation */
        {50, 10},            /* focus past the entities */
        {58, 5},             /* too many sounds */
        {58, 1},             /* a sound past the count */
        {59, 1},             /* reserved */
        {76, 4}, {77, 4},    /* player clip and flags */
        {78, 1}, {95, 1},    /* reserved */
        {228, 0x06},         /* an entity past the count shown */
        {229, 10}, {237, 3}, {237, 10}, /* moved entities out of range or order */
        {235, 5}, {236, 1},  /* clip, reserved */
    };
    uint8_t data[P2E_NET_MAX_BYTES + 1], buffer[P2E_NET_MAX_BYTES];
    P2eNetPacket p = party_packet(), result;
    size_t n, size;
    unsigned i;

    CHECK(p2e_net_encode(&p, data, sizeof data) == PARTY_SIZE);
    CHECK(!memcmp(data, party_bytes, PARTY_SIZE));
    CHECK(p2e_net_decode(&result, party_bytes, PARTY_SIZE));
    CHECK(result.kind == P2E_NET_PARTY_SNAPSHOT && result.session == SESSION && result.sequence == 5);
    CHECK(result.game.party.players[1].x == -256 && result.game.party.var[31] == -2 &&
          result.game.party.moved[1].y == -32768 && result.game.party.sounds[1] == 300);
    CHECK(p2e_net_encode(&result, buffer, sizeof buffer) == PARTY_SIZE && !memcmp(buffer, party_bytes, PARTY_SIZE));

    /* Every truncation, one byte too many, and too little room. */
    for (n = 0; n < PARTY_SIZE; ++n) {
        memcpy(buffer + sizeof buffer - n, party_bytes, n);
        invalid_wire(buffer + sizeof buffer - n, n);
        CHECK(!p2e_net_encode(&p, data, n));
    }
    memcpy(data, party_bytes, PARTY_SIZE);
    data[PARTY_SIZE] = 0;
    invalid_wire(data, PARTY_SIZE + 1u);
    ++data[24];
    invalid_wire(data, PARTY_SIZE + 1u);

    /* One damaged field at a time. */
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        memcpy(data, party_bytes, PARTY_SIZE);
        data[cases[i].offset] = (uint8_t)cases[i].value;
        if (cases[i].offset == 8) memset(data + 8, 0, 4);
        invalid_wire(data, PARTY_SIZE);
    }
    memcpy(data, party_bytes, PARTY_SIZE);
    memset(data + 32, 0, 8); /* no scene */
    invalid_wire(data, PARTY_SIZE);

    /* The largest there can be. */
    p.game.party.entity_count = P2E_NET_PARTY_ENTITIES;
    p.game.party.item_count = P2E_NET_PARTY_ITEMS;
    p.game.party.quest_count = P2E_NET_PARTY_QUESTS;
    p.game.party.moved_count = P2E_NET_PARTY_MOVED;
    for (i = 0; i < P2E_NET_PARTY_MOVED; ++i) p.game.party.moved[i] = (P2eNetPartyMoved){(uint16_t)i, 1, 1, 0};
    size = p2e_net_encode(&p, data, sizeof data);
    CHECK(size == 832u && size <= P2E_NET_MAX_BYTES);
    CHECK(p2e_net_decode(&result, data, size) && result.game.party.moved_count == P2E_NET_PARTY_MOVED);
    p.game.party.moved_count = P2E_NET_PARTY_MOVED + 1;
    invalid_packet(p);
    p = party_packet();
    p.game.party.entity_count = P2E_NET_PARTY_ENTITIES + 1;
    invalid_packet(p);
    p = party_packet();
    p.game.party.items[2] = 1; /* past the count */
    invalid_packet(p);
    p = party_packet();
    p.session = 0;
    invalid_packet(p);

    /* Random damage never gets through as anything but a canonical message. */
    {
        uint32_t seed = 0x70617274;
        unsigned accepted = 0;
        for (i = 0; i < 20000; ++i) {
            unsigned j;
            memcpy(data, party_bytes, PARTY_SIZE);
            for (j = 0; j < 1u + i % 4u; ++j)
                data[random_word(&seed) % PARTY_SIZE] ^= (uint8_t)(1u << (random_word(&seed) % 8));
            if (p2e_net_decode(&result, data, PARTY_SIZE)) {
                CHECK(p2e_net_encode(&result, buffer, sizeof buffer) == PARTY_SIZE);
                CHECK(!memcmp(data, buffer, PARTY_SIZE));
                ++accepted;
            }
        }
        CHECK(accepted > 0 && accepted < 20000);
    }
}


/* RACE_SNAPSHOT, written from the offsets of the wire document: two cars, the first a person's on
 * the grid line with a lap and a checkpoint behind it, the second the computer's, finished. */
#define RACE_SIZE 142u
static const uint8_t race_bytes[RACE_SIZE] = {
    0x4d,0x45,0x52,0x43, 2,0,10,1, 1,2,3,0x84, 5,0,0,0, 4,0,0,0, 1,0,0,0, 114,0,0,0,
    /* next tick, scene, 2 cars, 3 laps, ready check of 4 seats with 3 seated and 1 ready, 258 s */
    [28] = 0x10,0x20,0x30,0x40,
    [32] = 0xef,0xcd,0xab,0x89,0x67,0x45,0x23,0x01,
    [40] = 2, 3, 0x41, 0x13, 0x02,0x01,
    /* car 0: at (1, 2, -3) going 30 m/s along -z, heading 0.5, level; lap 1, next checkpoint 2, first;
     * grounded, control and active; serial 9; no finish time; 0x1234 steps raced */
    [46] = 0x00,0x00,0x80,0x3f, 0x00,0x00,0x00,0x40, 0x00,0x00,0x40,0xc0,
    [58] = 0,0,0,0, 0,0,0,0, 0x00,0x00,0xf0,0xc1,
    [70] = 0x00,0x00,0x00,0x3f,
    [74] = 0,0, 0xff,0x7f, 0,0,
    [80] = 1, 2, 1, 7, 9, 0,
    [86] = 0,0,0,0, 0x34,0x12,0,0,
    /* car 1: at (-1.5, 0.25, 100), velocity (1, -2, 0.5), heading -3, up (-1, 32766, 7); second;
     * active and the computer's; finished after 256 steps, raced 255 */
    [94] = 0x00,0x00,0xc0,0xbf, 0x00,0x00,0x80,0x3e, 0x00,0x00,0xc8,0x42,
    [106] = 0x00,0x00,0x80,0x3f, 0x00,0x00,0x00,0xc0, 0x00,0x00,0x00,0x3f,
    [118] = 0x00,0x00,0x40,0xc0,
    [122] = 0xff,0xff, 0xfe,0x7f, 0x07,0x00,
    [128] = 0, 1, 2, 20, 0, 0,
    [134] = 0x00,0x01,0,0, 0xff,0,0,0
};

static P2eNetPacket race_packet(void)
{
    P2eNetPacket p;
    memset(&p, 0, sizeof p);
    p.kind = P2E_NET_RACE_SNAPSHOT;
    p.session = SESSION;
    p.sequence = 5;
    p.ack.valid = 1;
    p.ack.newest = 4;
    p.ack.history = 1;
    p.game.race.next_tick = 0x40302010;
    p.game.race.scene_id = NONCE;
    p.game.race.car_count = 2;
    p.game.race.laps = 3;
    p.game.race.match.state = P2E_NETMATCH_READY;
    p.game.race.match.seats = 4;
    p.game.race.match.seated = 3;
    p.game.race.match.ready = 1;
    p.game.race.match.seconds = 0x0102;
    p.game.race.cars[0] = (P2eNetRaceCar){{1.0f, 2.0f, -3.0f}, {0.0f, 0.0f, -30.0f}, 0.5f, {0, 32767, 0}, 1, 2, 1,
                                          P2E_NET_CAR_GROUNDED | P2E_NET_CAR_CONTROL | P2E_NET_CAR_ACTIVE, 9, 0, 0x1234};
    p.game.race.cars[1] = (P2eNetRaceCar){{-1.5f, 0.25f, 100.0f}, {1.0f, -2.0f, 0.5f}, -3.0f, {-1, 32766, 7}, 0, 1, 2,
                                          P2E_NET_CAR_ACTIVE | P2E_NET_CAR_COMPUTER, 0, 256, 255};
    return p;
}

static void race_snapshot(void)
{
    static const struct { unsigned offset, value; } cases[] = {
        {4, 1},             /* the old version */
        {8, 0},             /* session */
        {24, 113},          /* body length */
        {26, 1},            /* reserved */
        {40, 0}, {40, 1}, {40, 3}, {40, 5}, /* no cars, and counts that disagree with the length */
        {41, 0}, {41, 100}, /* laps */
        {42, 0x45}, {42, 0x51}, /* a state and a seat count that do not exist */
        {43, 0x43},         /* ready but not seated */
        {49, 0x7f},         /* a position that is not finite */
        {69, 0x7f},         /* a velocity that is not a number */
        {73, 0x7f},         /* a heading that is not a heading */
        {75, 0x80},         /* a direction that is the one value a 16-bit field cannot hold */
        {81, 33}, {82, 5},  /* a checkpoint and a place that do not exist */
        {83, 0x20},         /* a flag that does not exist */
        {85, 1},            /* reserved */
        {131, 0x34},        /* the second car's flags */
        {133, 1},
    };
    uint8_t data[P2E_NET_MAX_BYTES + 1], buffer[P2E_NET_MAX_BYTES];
    P2eNetPacket p = race_packet(), result;
    size_t n;
    unsigned i;

    CHECK(p2e_net_encode(&p, data, sizeof data) == RACE_SIZE);
    CHECK(!memcmp(data, race_bytes, RACE_SIZE));
    CHECK(p2e_net_decode(&result, race_bytes, RACE_SIZE));
    CHECK(result.kind == P2E_NET_RACE_SNAPSHOT && result.session == SESSION && result.sequence == 5);
    CHECK(result.game.race.car_count == 2 && result.game.race.laps == 3 && result.game.race.match.state == P2E_NETMATCH_READY &&
          result.game.race.match.seats == 4 && result.game.race.match.ready == 1 && result.game.race.match.seconds == 258);
    CHECK(result.game.race.cars[0].position[2] == -3.0f && result.game.race.cars[0].velocity[2] == -30.0f &&
          result.game.race.cars[0].up[1] == 32767 && result.game.race.cars[0].race_steps == 0x1234);
    CHECK(result.game.race.cars[1].yaw == -3.0f && result.game.race.cars[1].up[0] == -1 &&
          result.game.race.cars[1].flags == (P2E_NET_CAR_ACTIVE | P2E_NET_CAR_COMPUTER) &&
          result.game.race.cars[1].finish_steps == 256);
    CHECK(p2e_net_encode(&result, buffer, sizeof buffer) == RACE_SIZE && !memcmp(buffer, race_bytes, RACE_SIZE));

    /* Every truncation, one byte too many, and too little room. */
    for (n = 0; n < RACE_SIZE; ++n) {
        memcpy(buffer + sizeof buffer - n, race_bytes, n);
        invalid_wire(buffer + sizeof buffer - n, n);
        CHECK(!p2e_net_encode(&p, data, n));
    }
    memcpy(data, race_bytes, RACE_SIZE);
    data[RACE_SIZE] = 0;
    invalid_wire(data, RACE_SIZE + 1u);
    ++data[24];
    invalid_wire(data, RACE_SIZE + 1u);

    /* One damaged field at a time. */
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        memcpy(data, race_bytes, RACE_SIZE);
        data[cases[i].offset] = (uint8_t)cases[i].value;
        if (cases[i].offset == 8) memset(data + 8, 0, 4);
        invalid_wire(data, RACE_SIZE);
    }
    memcpy(data, race_bytes, RACE_SIZE);
    memset(data + 32, 0, 8); /* no scene */
    invalid_wire(data, RACE_SIZE);

    /* The largest there can be: four cars, well inside a datagram. */
    p.game.race.car_count = P2E_NET_RACE_CARS;
    p.game.race.cars[2] = p.game.race.cars[3] = p.game.race.cars[0];
    n = p2e_net_encode(&p, data, sizeof data);
    CHECK(n == 238u && n <= P2E_NET_MAX_BYTES);
    CHECK(p2e_net_decode(&result, data, n) && result.game.race.car_count == 4);
    p.game.race.car_count = P2E_NET_RACE_CARS + 1;
    invalid_packet(p);
    p = race_packet();
    p.game.race.cars[2] = p.game.race.cars[0]; /* a car past the count */
    invalid_packet(p);
    p = race_packet();
    p.game.race.cars[0].position[0] = 1.0e30f;
    invalid_packet(p);
    p = race_packet();
    p.session = 0;
    invalid_packet(p);

    /* Random damage never gets through as anything but a canonical message. */
    {
        uint32_t seed = 0x72616365;
        unsigned accepted = 0;
        for (i = 0; i < 20000; ++i) {
            unsigned j;
            memcpy(data, race_bytes, RACE_SIZE);
            for (j = 0; j < 1u + i % 3u; ++j) {
                seed = seed * 1664525u + 1013904223u;
                data[(seed >> 8) % RACE_SIZE] ^= (uint8_t)(1u << ((seed >> 4) % 8u));
            }
            if (p2e_net_decode(&result, data, RACE_SIZE)) {
                CHECK(p2e_net_encode(&result, buffer, sizeof buffer) == RACE_SIZE);
                CHECK(!memcmp(data, buffer, RACE_SIZE));
                ++accepted;
            }
        }
        CHECK(accepted > 0 && accepted < 20000);
    }
}

int main(void)
{
    printf("bytes: packet %zu, window %zu, queue %zu, loopback %zu\n",
           sizeof(P2eNetPacket), sizeof(P2eNetWindow), sizeof(P2eNetQueue), sizeof(P2eNetLoopback));
    golden();
    rejection();
    window();
    queues();
    exchange();
    fuzz();
    world_snapshot();
    party_snapshot();
    race_snapshot();
    return 0;
}
