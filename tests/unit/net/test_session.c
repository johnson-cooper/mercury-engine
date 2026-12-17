#include "p2e/loopback.h"
#include "p2e/session.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

#define NONCE UINT64_C(0xabcdef0123456789)
#define CONTENT UINT64_C(0x876543210fedcba9)

static const P2eUdpEndpoint host = {{127,0,0,1}, 7000};
static const P2eUdpEndpoint player = {{127,0,0,1}, 7001};

typedef struct Datagram {
    uint8_t bytes[P2E_NET_HEADER_BYTES + 48]; /* INPUT is the largest */
    size_t length;
} Datagram;

typedef struct Link {
    P2eNetQueue queue;
    P2eUdpEndpoint destination;
    unsigned calls;
    int blocked;
} Link;

static int enqueue(void *context, const P2eUdpEndpoint *peer, const uint8_t *data, size_t length)
{
    Link *link = context;
    CHECK(peer->port == link->destination.port);
    CHECK(!memcmp(peer->address, link->destination.address, 4));
    ++link->calls;
    if (link->blocked) return 0;
    CHECK(p2e_net_send(&link->queue, data, length) == P2E_NET_OK);
    return 1;
}

static Datagram take(Link *link)
{
    Datagram d;
    CHECK(p2e_net_receive(&link->queue, d.bytes, sizeof d.bytes, &d.length) == P2E_NET_OK);
    CHECK(link->queue.count == 0);
    return d;
}

static Datagram encode(P2eNetPacket p)
{
    Datagram d;
    d.length = p2e_net_encode(&p, d.bytes, sizeof d.bytes);
    CHECK(d.length);
    return d;
}

static P2eNetPacket decode(Datagram d)
{
    P2eNetPacket p;
    CHECK(p2e_net_decode(&p, d.bytes, d.length));
    return p;
}

static void identical(Datagram a, Datagram b)
{
    CHECK(a.length == b.length && !memcmp(a.bytes, b.bytes, a.length));
}

static Datagram poll_client(P2eNetClient *client, uint64_t now)
{
    Link link = {.destination = host};
    CHECK(p2e_net_client_poll(client, now, enqueue, &link) == P2E_NET_SENT);
    return take(&link);
}

static Datagram reply(P2eNetServer *server, uint64_t now, P2eUdpEndpoint from, Datagram d)
{
    Link link = {.destination = from};
    CHECK(p2e_net_server_receive(server, now, (uint32_t)now, &from, d.bytes, d.length,
                                 enqueue, &link) == P2E_NET_SENT);
    return take(&link);
}

static void consume(P2eNetClient *client, uint64_t now, Datagram d)
{
    CHECK(p2e_net_client_receive(client, now, &host, d.bytes, d.length) == P2E_NET_CONSUMED);
}

/* Compare all bytes, including counters, clocks, allocator and receive windows. */
static void drop_server(P2eNetServer *server, uint64_t now, P2eUdpEndpoint from, Datagram d)
{
    P2eNetServer before;
    Link link = {.destination = from};
    memcpy(&before, server, sizeof before);
    CHECK(p2e_net_server_receive(server, now, 0, &from, d.bytes, d.length,
                                 enqueue, &link) == P2E_NET_IGNORED);
    CHECK(!link.calls && !memcmp(&before, server, sizeof before));
}

static void drop_client(P2eNetClient *client, uint64_t now, P2eUdpEndpoint from, Datagram d)
{
    P2eNetClient before;
    memcpy(&before, client, sizeof before);
    CHECK(p2e_net_client_receive(client, now, &from, d.bytes, d.length) == P2E_NET_IGNORED);
    CHECK(!memcmp(&before, client, sizeof before));
}

static Datagram rejection(P2eNetServer *server, uint64_t now, P2eUdpEndpoint from,
                          P2eNetPacket request, uint8_t reason)
{
    P2eNetServer before;
    Datagram d;
    P2eNetPacket p;
    memcpy(&before, server, sizeof before);
    d = reply(server, now, from, encode(request));
    p = decode(d);
    CHECK(p.kind == P2E_NET_REJECT && p.reason == reason && p.nonce == request.nonce);
    CHECK(!memcmp(&before, server, sizeof before));
    return d;
}

static Datagram send_input(P2eNetClient *client, uint64_t now);

static void test_loss(void)
{
    P2eNetClient client;
    P2eNetServer server, before;
    Link link = {.destination = host};
    Datagram hello, welcome, ready, ack;
    P2eNetPacket p;
    CHECK(p2e_net_server_init(&server, 2, CONTENT, 30, 15));
    CHECK(p2e_net_client_start(&client, &host, NONCE, CONTENT, 0));
    hello = poll_client(&client, 0);
    welcome = reply(&server, 1, player, hello); /* lost */
    CHECK(!server.slots[0].established);
    memcpy(&before, &server, sizeof before);
    CHECK(p2e_net_client_poll(&client, 249, enqueue, &link) == P2E_NET_IGNORED);
    identical(hello, poll_client(&client, 250));
    identical(welcome, reply(&server, 251, player, hello));
    CHECK(!memcmp(&before, &server, sizeof before));
    consume(&client, 252, welcome);
    CHECK(client.phase == P2E_NET_WAIT_ACK && client.session == server.slots[0].session);
    CHECK(client.server_tick == 1 && client.player_slot == 0);
    CHECK(client.simulation_hz == 30 && client.snapshot_hz == 15);
    ready = poll_client(&client, 252);
    CHECK(decode(ready).sequence == 0);
    ack = reply(&server, 253, player, ready); /* lost */
    CHECK(decode(ack).sequence == 0 && decode(ack).ack.newest == 0);
    CHECK(server.slots[0].established && client.phase == P2E_NET_WAIT_ACK);
    drop_server(&server, 254, player, ready);
    drop_client(&client, 255, host, welcome);
    memcpy(&before, &server, sizeof before);
    identical(welcome, reply(&server, 256, player, hello));
    CHECK(!memcmp(&before, &server, sizeof before));
    p = decode(hello);
    ++p.nonce;
    rejection(&server, 257, player, p, P2E_NET_CAPACITY_UNAVAILABLE);
    CHECK(p2e_net_client_poll(&client, 501, enqueue, &link) == P2E_NET_IGNORED);
    ready = poll_client(&client, 502);
    CHECK(decode(ready).sequence == 1);
    ack = reply(&server, 503, player, ready);
    p = decode(ack);
    CHECK(p.kind == P2E_NET_ACK_ONLY && p.sequence == 1 && p.session == client.session);
    CHECK(p.ack.newest == 1 && p.ack.history == 1 && !server.slots[1].session);
    consume(&client, 504, ack);
    CHECK(client.phase == P2E_NET_ESTABLISHED);
    drop_client(&client, 505, host, ack);
    drop_client(&client, 506, host, welcome);
    CHECK(p2e_net_client_poll(&client, 1000, enqueue, &link) == P2E_NET_IGNORED);
    CHECK(!link.calls);
    p.sequence = 2;
    link.destination = player;
    ack = encode(p);
    CHECK(p2e_net_server_receive(&server, 1000, 0, &player, ack.bytes, ack.length,
                                 enqueue, &link) == P2E_NET_CONSUMED);
    CHECK(!link.calls && server.slots[0].received.newest == 2);
    drop_server(&server, 1001, player, ack);
    drop_client(&client, 15504, host, ack); /* deadline, even without polling */
    CHECK(p2e_net_client_poll(&client, 15504, enqueue, &link) == P2E_NET_IGNORED);
    CHECK(client.phase == P2E_NET_EXPIRED);
    p2e_net_server_expire(&server, 15999);
    CHECK(server.slots[0].established);
    p2e_net_server_expire(&server, 16000);
    CHECK(!server.slots[0].session);
}

static void test_validation(void)
{
    P2eNetClient client;
    P2eNetServer server;
    P2eUdpEndpoint other = {{127,0,0,2}, 7001};
    Datagram hello, welcome, ready, ack, invalid;
    P2eNetPacket p;
    Link link = {.destination = host, .blocked = 1};
    CHECK(p2e_net_server_init(&server, 2, CONTENT, 60, 60));
    CHECK(p2e_net_client_start(&client, &host, NONCE, CONTENT, 0));
    hello = poll_client(&client, 0);
    invalid = hello;
    invalid.bytes[4] = 3;
    drop_server(&server, 1, player, invalid);
    --hello.length;
    drop_server(&server, 1, player, hello);
    ++hello.length;
    welcome = reply(&server, 2, player, hello);
    drop_server(&server, 2, player, welcome);
    drop_client(&client, 2, host, hello);
    drop_client(&client, 2, player, welcome);
    other.port = host.port;
    drop_client(&client, 2, other, welcome);
    p = decode(welcome);
    p.nonce ^= UINT64_C(1) << 63;
    drop_client(&client, 2, host, encode(p));
    p.nonce = NONCE;
    p.fingerprint ^= UINT64_C(1) << 63;
    drop_client(&client, 2, host, encode(p));
    invalid = welcome;
    invalid.bytes[5] = 1;
    drop_client(&client, 2, host, invalid);
    consume(&client, 3, welcome);

    p = (P2eNetPacket){.kind = P2E_NET_ACK_ONLY, .session = client.session, .ack = {.valid = 1}};
    ack = encode(p);
    drop_server(&server, 3, player, ack);
    drop_client(&client, 3, host, ack);
    CHECK(p2e_net_client_poll(&client, 3, enqueue, &link) == P2E_NET_SEND_FAILED);
    drop_client(&client, 4, host, ack);
    ready = poll_client(&client, 253);
    CHECK(decode(ready).sequence == 0);
    other.port = player.port;
    drop_server(&server, 254, other, ready);
    drop_server(&server, 254, host, ready);
    drop_client(&client, 254, host, ready);
    p.ack.newest = 1; /* a future READY */
    drop_client(&client, 254, host, encode(p));
    p = decode(ready);
    ++p.session;
    drop_server(&server, 254, player, encode(p));
    link.destination = player;
    CHECK(p2e_net_server_receive(&server, 255, 0, &player, ready.bytes, ready.length,
                                 enqueue, &link) == P2E_NET_SEND_FAILED);
    CHECK(server.slots[0].established && !server.slots[0].next_sequence);
    ready = poll_client(&client, 753);
    ack = reply(&server, 754, player, ready);
    p = decode(ack);
    CHECK(p.sequence == 0 && p.ack.newest == 1);
    drop_client(&client, 755, player, ack);
    ++p.session;
    drop_client(&client, 755, host, encode(p));
    --p.session;
    p.ack.newest = 32;
    p.ack.history = 0;
    drop_client(&client, 755, host, encode(p));
    p.ack.history = UINT32_C(1) << 31; /* READY zero cannot legitimize head 32 */
    drop_client(&client, 756, host, encode(p));
    consume(&client, 757, ack);
    CHECK(client.phase == P2E_NET_ESTABLISHED);
    ++p.sequence;
    drop_client(&client, 758, host, encode(p));
}

static void test_reordered_receipts(void)
{
    P2eNetClient client;
    P2eNetServer server;
    Datagram ready0, ready1, ack0, ack1;
    P2eNetPacket p;
    CHECK(p2e_net_server_init(&server, 1, CONTENT, 30, 15));
    CHECK(p2e_net_client_start(&client, &host, NONCE, CONTENT, 0));
    consume(&client, 0, reply(&server, 0, player, poll_client(&client, 0)));
    ready0 = poll_client(&client, 0);
    ready1 = poll_client(&client, 250);
    ack0 = reply(&server, 251, player, ready1);
    ack1 = reply(&server, 252, player, ready0);
    p = decode(ack1);
    CHECK(p.ack.newest == 1 && p.ack.history == 1);
    /* A third READY leaves before either reply arrives. Both ACK heads are
     * genuine even though neither describes the most recent send. */
    CHECK(decode(poll_client(&client, 750)).sequence == 2);
    consume(&client, 751, ack1);
    CHECK(client.phase == P2E_NET_ESTABLISHED);
    consume(&client, 752, ack0);
    CHECK(client.received.newest == 1 && client.received.history == 1);
    drop_client(&client, 753, host, ack1);
}

static void test_server_receipts(void)
{
    P2eNetServer server;
    P2eNetPacket hello = {.kind = P2E_NET_HELLO, .nonce = NONCE};
    P2eNetPacket p = {.kind = P2E_NET_READY, .ack = {.valid = 1}};
    Link link = {.destination = player, .blocked = 1};
    Datagram d;
    CHECK(p2e_net_server_init(&server, 1, 0, 30, 15));
    p.session = decode(reply(&server, 0, player, encode(hello))).session;
    drop_server(&server, 1, player, encode(p)); /* WELCOME was unsequenced */
    p.ack.valid = 0;
    d = encode(p);
    CHECK(p2e_net_server_receive(&server, 2, 0, &player, d.bytes, d.length,
                                 enqueue, &link) == P2E_NET_SEND_FAILED);
    p.sequence = 1;
    p.ack.valid = 1;
    p.kind = P2E_NET_ACK_ONLY;
    drop_server(&server, 3, player, encode(p)); /* ACK zero failed to leave */
    p.kind = P2E_NET_READY;
    drop_server(&server, 4, player, encode(p));
    p.ack.valid = 0;
    CHECK(decode(reply(&server, 5, player, encode(p))).sequence == 0);
    p.sequence = 2;
    p.ack = (P2eNetWindow){.valid = 1, .newest = 1, .history = 1};
    drop_server(&server, 6, player, encode(p));
    p.kind = P2E_NET_ACK_ONLY;
    drop_server(&server, 7, player, encode(p));
    p.ack.newest = UINT32_MAX; /* would look one behind zero before first wrap */
    drop_server(&server, 8, player, encode(p));

    /* Seed the counter just before wrap instead of sending 2^32 packets. */
    server.slots[0].next_sequence = UINT32_MAX;
    drop_server(&server, 9, player, encode(p));
    p.kind = P2E_NET_READY;
    p.ack.newest = UINT32_MAX - 1u;
    CHECK(decode(reply(&server, 10, player, encode(p))).sequence == UINT32_MAX);
    ++p.sequence;
    p.ack.newest = 0;
    drop_server(&server, 11, player, encode(p));
    p.ack.newest = UINT32_MAX;
    CHECK(decode(reply(&server, 12, player, encode(p))).sequence == 0);
    ++p.sequence;
    p.kind = P2E_NET_ACK_ONLY;
    p.ack.newest = 1;
    drop_server(&server, 13, player, encode(p));
    p.ack.newest = UINT32_C(0x80000000);
    drop_server(&server, 14, player, encode(p));
    p.ack.newest = UINT32_MAX; /* delayed across wrap */
    link.blocked = 0;
    link.calls = 0;
    d = encode(p);
    CHECK(p2e_net_server_receive(&server, 15, 0, &player, d.bytes, d.length,
                                 enqueue, &link) == P2E_NET_CONSUMED);
    CHECK(!link.calls && server.slots[0].last_ms == 15);
}

static void test_windows(void)
{
    P2eNetClient client;
    P2eNetServer server;
    Datagram hello, ack;
    P2eNetPacket ready, p;
    CHECK(p2e_net_server_init(&server, 1, 0, 1, 1));
    CHECK(p2e_net_client_start(&client, &host, 1, 0, 0));
    hello = poll_client(&client, 0);
    consume(&client, 0, reply(&server, 0, player, hello));
    ready = decode(poll_client(&client, 0));
    ack = reply(&server, 0, player, encode(ready));
    consume(&client, 0, ack);
    CHECK(client.phase == P2E_NET_ESTABLISHED && server.slots[0].established);
    p = decode(ack);

    ready.sequence = p.sequence = UINT32_C(0x80000000);
    drop_server(&server, 1, player, encode(ready));
    drop_client(&client, 1, host, encode(p));
    ready.sequence = p.sequence = UINT32_MAX - 32u;
    drop_server(&server, 2, player, encode(ready));
    drop_client(&client, 2, host, encode(p));
    ready.sequence = p.sequence = UINT32_MAX - 31u;
    ready.ack = client.received;
    ack = reply(&server, 3, player, encode(ready));
    CHECK(decode(ack).ack.history == UINT32_C(0x80000000));
    consume(&client, 3, encode(p));
    CHECK(client.received.history == UINT32_C(0x80000000));
    drop_server(&server, 4, player, encode(ready));
    drop_client(&client, 4, host, encode(p));
}

/* HELLOs that are never followed by READY, from as many ports as they like,
 * must not keep an honest client out of a seat nobody sits in (M-051). */
static void test_half_open(void)
{
    static const P2eUdpEndpoint second = {{127,0,0,1}, 7002}, third = {{127,0,0,1}, 7003};
    P2eNetServer server;
    P2eNetClient one, two, late;
    P2eNetPacket flood = {.kind = P2E_NET_HELLO, .nonce = 1, .fingerprint = CONTENT}, p;
    P2eUdpEndpoint from = {{127,0,0,1}, 20000};
    Datagram hello, welcome, ready, ack, stale;
    Link link = {.destination = player};
    P2eNetInput got;
    unsigned i, slot;
    CHECK(p2e_net_server_init(&server, 2, CONTENT, 60, 15));
    for (i = 0; i < 1000; ++i, ++from.port, ++flood.nonce) reply(&server, 1, from, encode(flood));

    CHECK(p2e_net_client_start(&one, &host, NONCE, CONTENT, 10));
    hello = poll_client(&one, 10);
    welcome = reply(&server, 10, player, hello);
    CHECK(decode(welcome).kind == P2E_NET_WELCOME);
    consume(&one, 11, welcome);
    for (i = 0; i < 1000; ++i, ++from.port, ++flood.nonce) reply(&server, 12, from, encode(flood));
    ready = poll_client(&one, 20);

    /* Only the port it was given to, and only unaltered. */
    drop_server(&server, 20, second, ready);
    p = decode(ready);
    ++p.session;
    drop_server(&server, 20, player, encode(p));

    ack = reply(&server, 20, player, ready);
    CHECK(decode(ack).kind == P2E_NET_ACK_ONLY);
    consume(&one, 21, ack);
    CHECK(one.phase == P2E_NET_ESTABLISHED && server.slots[one.player_slot].established &&
          server.slots[one.player_slot].session == one.session);
    stale = send_input(&one, 22);
    CHECK(p2e_net_server_receive_input(&server, 22, 0, &player, stale.bytes, stale.length, enqueue, &link,
                                       &slot, &got) == P2E_NET_DELIVERED && slot == one.player_slot);

    /* The second takes the other seat; a third then hears that it is full. */
    CHECK(p2e_net_client_start(&two, &host, NONCE + 1, CONTENT, 30));
    hello = poll_client(&two, 30);
    welcome = reply(&server, 30, second, hello);
    consume(&two, 31, welcome);
    CHECK(two.player_slot != one.player_slot);
    link.destination = second;
    ready = poll_client(&two, 40);
    consume(&two, 41, reply(&server, 40, second, ready));
    CHECK(two.phase == P2E_NET_ESTABLISHED && server.slots[two.player_slot].session == two.session);
    CHECK(p2e_net_client_start(&late, &host, NONCE + 2, CONTENT, 50));
    p = decode(reply(&server, 50, third, poll_client(&late, 50)));
    CHECK(p.kind == P2E_NET_REJECT && p.reason == P2E_NET_CAPACITY_UNAVAILABLE);

    /* A READY that comes too late for its WELCOME takes nothing. */
    CHECK(p2e_net_server_init(&server, 1, CONTENT, 60, 15));
    reply(&server, 0, from, encode(flood));
    CHECK(p2e_net_client_start(&late, &host, NONCE, CONTENT, 1000));
    welcome = reply(&server, 1000, player, poll_client(&late, 1000));
    consume(&late, 1001, welcome);
    ready = poll_client(&late, 1001);
    drop_server(&server, 1000 + P2E_NET_PENDING_MS, player, ready);
    /* Nor does one another run of a server gave out. */
    server.secret = 99;
    drop_server(&server, 1002, player, ready);
}

static void test_pool(void)
{
    P2eNetServer server, before;
    P2eNetClient client;
    P2eUdpEndpoint from = player;
    P2eNetPacket hello = {.kind = P2E_NET_HELLO, .nonce = NONCE, .fingerprint = CONTENT};
    P2eNetPacket welcome, ready = {.kind = P2E_NET_READY};
    Datagram cached = {0};
    unsigned i, j;
    CHECK(p2e_net_server_init(&server, 16, CONTENT, 30, 20));
    memcpy(&before, &server, sizeof before);
    CHECK(!p2e_net_server_init(&server, 0, CONTENT, 30, 20));
    CHECK(!p2e_net_server_init(&server, 17, CONTENT, 30, 20));
    CHECK(!p2e_net_server_init(&server, 1, CONTENT, 61, 20));
    CHECK(!p2e_net_server_init(&server, 1, CONTENT, 30, 31));
    CHECK(!p2e_net_server_init(&server, 1, CONTENT, 30, 0));
    CHECK(!memcmp(&before, &server, sizeof before));
    CHECK(!p2e_net_client_start(&client, &host, 0, CONTENT, 0));
    for (i = 0; i < 16; ++i) {
        Datagram d;
        if (i == 1) server.next_session = UINT32_MAX; /* wrap onto occupied ID 1 */
        d = reply(&server, i, from, encode(hello));
        welcome = decode(d);
        CHECK(welcome.kind == P2E_NET_WELCOME && welcome.player_slot == i);
        CHECK(welcome.session == server.slots[i].session && welcome.session);
        for (j = 0; j < i; ++j) CHECK(server.slots[j].session != welcome.session);
        if (i == 0) ready.session = welcome.session;
        if (i == 15) cached = d;
        ++from.port;
    }
    CHECK(server.slots[1].session == UINT32_MAX && server.slots[2].session == 2);
    /* Every seat half taken: welcomed, with nothing kept (test_half_open). */
    memcpy(&before, &server, sizeof before);
    welcome = decode(reply(&server, 16, from, encode(hello)));
    CHECK(welcome.kind == P2E_NET_WELCOME && welcome.player_slot < 16 && (welcome.session & UINT32_C(0x80000000)));
    CHECK(!memcmp(before.slots, server.slots, sizeof before.slots));
    --from.port;
    identical(cached, reply(&server, 17, from, encode(hello)));
    p2e_net_server_expire(&server, P2E_NET_PENDING_MS - 1u);
    CHECK(server.slots[0].session == ready.session);
    drop_server(&server, P2E_NET_PENDING_MS, player, encode(ready));
    /* The expired hole comes before a live endpoint. Do not bind it twice. */
    identical(cached, reply(&server, P2E_NET_PENDING_MS, from, encode(hello)));
    ++hello.nonce;
    rejection(&server, P2E_NET_PENDING_MS, from, hello, P2E_NET_CAPACITY_UNAVAILABLE);
    welcome = decode(reply(&server, P2E_NET_PENDING_MS, player, encode(hello)));
    CHECK(welcome.player_slot == 0 && welcome.session != ready.session);
    drop_server(&server, P2E_NET_PENDING_MS, player, encode(ready));
    p2e_net_server_expire(&server, P2E_NET_PENDING_MS + 15u);
    CHECK(server.slots[0].session == welcome.session);
    for (i = 1; i < 16; ++i) CHECK(!server.slots[i].session);
}

static void test_reject(void)
{
    P2eNetClient client;
    P2eNetServer server;
    P2eNetPacket hello;
    Datagram reject;
    CHECK(p2e_net_server_init(&server, 1, 0, 30, 15));
    CHECK(p2e_net_client_start(&client, &host, NONCE, CONTENT, 0));
    hello = decode(poll_client(&client, 0));
    reject = rejection(&server, 1, player, hello, P2E_NET_CONTENT_MISMATCH);
    drop_client(&client, 1, player, reject);
    ++hello.nonce;
    drop_client(&client, 1, host, rejection(&server, 1, player, hello, P2E_NET_CONTENT_MISMATCH));
    consume(&client, 2, reject);
    CHECK(client.phase == P2E_NET_REJECTED && client.reason == P2E_NET_CONTENT_MISMATCH);
    drop_client(&client, 3, host, reject);
}

static void test_blocked_hello(void)
{
    P2eNetClient client;
    P2eNetServer server;
    Link link = {.destination = host, .blocked = 1};
    P2eNetPacket request = {.kind = P2E_NET_HELLO, .nonce = NONCE};
    Datagram hello = encode(request);
    Datagram welcome;
    CHECK(p2e_net_server_init(&server, 1, 0, 30, 15));
    CHECK(p2e_net_client_start(&client, &host, NONCE, 0, 0));
    CHECK(p2e_net_client_poll(&client, 0, enqueue, &link) == P2E_NET_SEND_FAILED);
    link.destination = player;
    CHECK(p2e_net_server_receive(&server, 1, 42, &player, hello.bytes, hello.length,
                                 enqueue, &link) == P2E_NET_SEND_FAILED);
    welcome = reply(&server, 2, player, hello);
    CHECK(decode(welcome).server_tick == 42 && server.slots[0].last_ms == 1);
    drop_client(&client, 2, host, welcome);
    identical(hello, poll_client(&client, 250));
    consume(&client, 251, welcome);
    CHECK(client.phase == P2E_NET_WAIT_ACK);

    /* A caller can reuse the stored endpoint when the old slot expires. */
    link.blocked = 0;
    ++request.nonce;
    hello = encode(request);
    CHECK(p2e_net_server_receive(&server, 10001, 43, &server.slots[0].peer,
                                 hello.bytes, hello.length, enqueue, &link) == P2E_NET_SENT);
    CHECK(decode(take(&link)).session != client.session);
    CHECK(server.slots[0].peer.port == player.port);
}

static void test_deadlines(void)
{
    const unsigned times[] = {0, 250, 750, 1750, 3750};
    const uint64_t start = UINT64_MAX - 500u;
    P2eNetClient client;
    P2eNetServer server;
    Datagram hello, welcome, packet = {0};
    unsigned i, phase;
    CHECK(p2e_net_server_init(&server, 1, CONTENT, 30, 15));
    for (phase = 0; phase < 2; ++phase) {
        Link link = {.destination = host};
        CHECK(p2e_net_client_start(&client, &host, NONCE + phase, CONTENT, start));
        if (phase) {
            hello = poll_client(&client, start);
            welcome = reply(&server, start, player, hello);
            consume(&client, start, welcome);
        }
        for (i = 0; i < sizeof times / sizeof times[0]; ++i) {
            uint64_t now = start + times[i];
            if (i) CHECK(p2e_net_client_poll(&client, now - 1, enqueue, &link) == P2E_NET_IGNORED);
            packet = poll_client(&client, now);
            CHECK(decode(packet).kind == (phase ? P2E_NET_READY : P2E_NET_HELLO));
            CHECK(decode(packet).sequence == (phase ? i : 0));
            CHECK(p2e_net_client_poll(&client, now, enqueue, &link) == P2E_NET_IGNORED);
        }
        CHECK(p2e_net_client_poll(&client, start + 4999u, enqueue, &link) == P2E_NET_IGNORED);
        CHECK(client.phase == (phase ? P2E_NET_WAIT_ACK : P2E_NET_WAIT_WELCOME));
        drop_client(&client, start + 5000u, host, reply(&server, start + 5000u, player, packet));
        CHECK(p2e_net_client_poll(&client, start + 5000u, enqueue, &link) == P2E_NET_IGNORED);
        CHECK(client.phase == P2E_NET_EXPIRED && !link.calls);
        CHECK(p2e_net_server_init(&server, 1, CONTENT, 30, 15));
    }
}

/* --- Game messages over an established session ---------------------------- */

static void establish(P2eNetClient *client, P2eNetServer *server)
{
    CHECK(p2e_net_server_init(server, 2, CONTENT, 60, 15));
    CHECK(p2e_net_client_start(client, &host, NONCE, CONTENT, 0));
    consume(client, 0, reply(server, 0, player, poll_client(client, 0)));
    consume(client, 0, reply(server, 0, player, poll_client(client, 0)));
    CHECK(client->phase == P2E_NET_ESTABLISHED && server->slots[0].established);
}

static const P2eNetInput held = {.newest_tick = 7, .count = 2,
                                 .samples = {{0x4020, 32767, -32767, 0, 1}, {0x0080, 0, 0, 0, 0}}};
static const P2eNetSnapshot world = {.scene_id = 9, .next_tick = 44,
                                     .actors = {{11, -256, 512}, {12, 768, -1024}}};

static Datagram send_input(P2eNetClient *client, uint64_t now)
{
    Link link = {.destination = host};
    CHECK(p2e_net_client_send(client, now, &held, enqueue, &link) == P2E_NET_SENT);
    return take(&link);
}

static Datagram send_snapshot(P2eNetServer *server, uint64_t now)
{
    Link link = {.destination = player};
    CHECK(p2e_net_server_send(server, now, 0, &world, enqueue, &link) == P2E_NET_SENT);
    return take(&link);
}

static void take_input(P2eNetServer *server, uint64_t now, Datagram d)
{
    Link link = {.destination = player};
    P2eNetInput got = {0};
    unsigned slot = 99;
    CHECK(p2e_net_server_receive_input(server, now, 0, &player, d.bytes, d.length, enqueue, &link,
                                       &slot, &got) == P2E_NET_DELIVERED);
    CHECK(!link.calls && slot == 0 && got.newest_tick == held.newest_tick && got.count == held.count);
    CHECK(!memcmp(got.samples, held.samples, sizeof got.samples));
}

static void drop_input(P2eNetServer *server, uint64_t now, P2eUdpEndpoint from, Datagram d)
{
    P2eNetServer before;
    Link link = {.destination = from};
    P2eNetInput got, original;
    unsigned slot = 99;
    memcpy(&before, server, sizeof before);
    memset(&got, 0x5a, sizeof got);
    memcpy(&original, &got, sizeof original);
    CHECK(p2e_net_server_receive_input(server, now, 0, &from, d.bytes, d.length, enqueue, &link,
                                       &slot, &got) == P2E_NET_IGNORED);
    CHECK(!link.calls && slot == 99 && !memcmp(&original, &got, sizeof original));
    CHECK(!memcmp(&before, server, sizeof before));
}

static void take_snapshot(P2eNetClient *client, uint64_t now, Datagram d)
{
    P2eNetSnapshot got = {0};
    P2eNetPacket packet = decode(d);
    CHECK(p2e_net_client_receive_snapshot(client, now, &host, d.bytes, d.length, &got) == P2E_NET_DELIVERED);
    CHECK(got.scene_id == world.scene_id && got.next_tick == world.next_tick);
    CHECK(got.actors[1].entity_id == 12 && got.actors[1].y == -1024);
    CHECK(client->snapshot_ack.valid == packet.ack.valid &&
          client->snapshot_ack.newest == packet.ack.newest &&
          client->snapshot_ack.history == packet.ack.history);
}

static void drop_snapshot(P2eNetClient *client, uint64_t now, P2eUdpEndpoint from, Datagram d)
{
    P2eNetClient before;
    P2eNetSnapshot got, original;
    memcpy(&before, client, sizeof before);
    memset(&got, 0x5a, sizeof got);
    memcpy(&original, &got, sizeof original);
    CHECK(p2e_net_client_receive_snapshot(client, now, &from, d.bytes, d.length, &got) == P2E_NET_IGNORED);
    CHECK(!memcmp(&original, &got, sizeof original) && !memcmp(&before, client, sizeof before));
}

static void test_game_receive_windows(void)
{
    static const struct {
        uint32_t sequence, newest, history;
        int delivered;
    } cases[] = {
        {0, 0, UINT32_C(2), 1},                         /* wrap, leaving UINT32_MAX unseen */
        {UINT32_MAX, 0, UINT32_C(3), 1},                /* reordered across wrap */
        {0u - 32u, 0, UINT32_C(0x80000003), 1},         /* oldest in the window */
        {0u - 32u, 0, UINT32_C(0x80000003), 0},         /* duplicate at that boundary */
        {0u - 33u, 0, UINT32_C(0x80000003), 0},         /* stale by one */
        {UINT32_C(0x80000000), 0, UINT32_C(0x80000003), 0}, /* ambiguous */
        {1, 1, UINT32_C(7), 1}                          /* rejection leaves next advance intact */
    };
    P2eNetClient client;
    P2eNetServer server;
    P2eNetPacket input, snapshot;
    unsigned i;
    establish(&client, &server);
    input = decode(send_input(&client, 1));
    snapshot = decode(send_snapshot(&server, 1));
    /* Start both already-established windows just before rollover. The ACK
     * head remains zero, the sequence of the corresponding handshake packet. */
    client.received.newest = server.slots[0].received.newest = UINT32_MAX - 1u;
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        uint64_t now = 2u + i;
        input.sequence = snapshot.sequence = cases[i].sequence;
        if (cases[i].delivered) {
            take_input(&server, now, encode(input));
            take_snapshot(&client, now, encode(snapshot));
            CHECK(server.slots[0].last_ms == now && client.phase_ms == now);
        } else {
            drop_input(&server, now, player, encode(input));
            drop_snapshot(&client, now, host, encode(snapshot));
        }
        CHECK(server.slots[0].received.newest == cases[i].newest &&
              server.slots[0].received.history == cases[i].history);
        CHECK(client.received.newest == cases[i].newest && client.received.history == cases[i].history);
    }
}

static void test_game_input(void)
{
    P2eNetClient client;
    P2eNetServer server;
    P2eUdpEndpoint other = {{127,0,0,1}, 7002};
    Link link = {.destination = host, .blocked = 1};
    Datagram d, invalid;
    P2eNetPacket p;

    /* Nothing leaves before the session is established. */
    CHECK(p2e_net_server_init(&server, 2, CONTENT, 60, 15));
    CHECK(p2e_net_client_start(&client, &host, NONCE, CONTENT, 0));
    CHECK(p2e_net_client_send(&client, 0, &held, enqueue, &link) == P2E_NET_IGNORED);
    consume(&client, 0, reply(&server, 0, player, poll_client(&client, 0)));
    CHECK(client.phase == P2E_NET_WAIT_ACK);
    CHECK(p2e_net_client_send(&client, 0, &held, enqueue, &link) == P2E_NET_IGNORED);
    CHECK(p2e_net_server_send(&server, 0, 0, &world, enqueue, &link) == P2E_NET_IGNORED);
    CHECK(p2e_net_server_send(&server, 0, 1, &world, enqueue, &link) == P2E_NET_IGNORED);
    CHECK(p2e_net_server_send(&server, 0, 2, &world, enqueue, &link) == P2E_NET_IGNORED);
    CHECK(!link.calls);
    /* INPUT for a slot that has not seen READY is not delivered. */
    p = (P2eNetPacket){.kind = P2E_NET_INPUT, .session = client.session, .game = {.input = held}};
    drop_input(&server, 0, player, encode(p));

    establish(&client, &server);
    /* A failed send keeps the sequence; the next one reuses it. */
    CHECK(p2e_net_client_send(&client, 1, &held, enqueue, &link) == P2E_NET_SEND_FAILED);
    CHECK(client.next_sequence == 1);
    d = send_input(&client, 1);
    p = decode(d);
    CHECK(p.kind == P2E_NET_INPUT && p.session == client.session && p.sequence == 1);
    CHECK(p.ack.valid && p.ack.newest == client.received.newest && client.next_sequence == 2);

    /* The handshake-only entry point leaves game traffic alone. */
    drop_server(&server, 2, player, d);
    drop_input(&server, 2, other, d);
    ++p.session;
    drop_input(&server, 2, player, encode(p));
    --p.session;
    p.ack.newest = server.slots[0].next_sequence; /* never sent */
    drop_input(&server, 2, player, encode(p));
    drop_input(&server, 2, player, send_snapshot(&server, 2)); /* wrong direction */
    invalid = d;
    invalid.bytes[P2E_NET_HEADER_BYTES + 4] = 5; /* sample count */
    drop_input(&server, 2, player, invalid);
    take_input(&server, 10000, d);
    drop_input(&server, 10001, player, d); /* duplicate */

    /* INPUT refreshed the idle deadline, which was 0 + 15000. */
    p2e_net_server_expire(&server, 10000 + P2E_NET_IDLE_MS - 1u);
    CHECK(server.slots[0].established);
    CHECK(p2e_net_server_send(&server, 10000 + P2E_NET_IDLE_MS, 0, &world, enqueue, &link) ==
          P2E_NET_IGNORED);
    d = send_input(&client, 3);
    drop_input(&server, 10000 + P2E_NET_IDLE_MS, player, d);

    /* An input the codec refuses costs no sequence number. */
    {
        P2eNetInput bad = held;
        uint32_t next = client.next_sequence;
        bad.count = 0;
        link.blocked = 0;
        link.calls = 0;
        CHECK(p2e_net_client_send(&client, 4, &bad, enqueue, &link) == P2E_NET_SEND_FAILED);
        CHECK(client.next_sequence == next && !link.calls);
    }
    CHECK(p2e_net_client_send(&client, P2E_NET_IDLE_MS, &held, enqueue, &link) == P2E_NET_IGNORED);
    CHECK(client.phase == P2E_NET_EXPIRED && !link.calls);
}

static void test_game_snapshot(void)
{
    P2eNetClient client;
    P2eNetServer server;
    P2eUdpEndpoint other = {{127,0,0,1}, 7002};
    Link link = {.destination = player, .blocked = 1};
    Datagram d;
    P2eNetPacket p;

    /* A client still waiting for its acknowledgment takes no snapshot. */
    CHECK(p2e_net_server_init(&server, 2, CONTENT, 60, 15));
    CHECK(p2e_net_client_start(&client, &host, NONCE, CONTENT, 0));
    consume(&client, 0, reply(&server, 0, player, poll_client(&client, 0)));
    p = (P2eNetPacket){.kind = P2E_NET_SNAPSHOT, .session = client.session, .game = {.snapshot = world}};
    drop_snapshot(&client, 0, host, encode(p));

    establish(&client, &server);
    CHECK(p2e_net_server_send(&server, 1, 0, &world, enqueue, &link) == P2E_NET_SEND_FAILED);
    CHECK(server.slots[0].next_sequence == 1);
    {
        P2eNetSnapshot bad = world;
        bad.scene_id = 0;
        CHECK(p2e_net_server_send(&server, 1, 0, &bad, enqueue, &link) == P2E_NET_SEND_FAILED);
        CHECK(server.slots[0].next_sequence == 1);
    }
    d = send_snapshot(&server, 1);
    p = decode(d);
    CHECK(p.kind == P2E_NET_SNAPSHOT && p.session == client.session && p.sequence == 1);
    CHECK(p.ack.valid && p.ack.newest == server.slots[0].received.newest);

    drop_client(&client, 2, host, d); /* handshake-only entry point */
    drop_snapshot(&client, 2, other, d);
    ++p.session;
    drop_snapshot(&client, 2, host, encode(p));
    --p.session;
    p.ack.newest = client.next_sequence;
    drop_snapshot(&client, 2, host, encode(p));
    drop_snapshot(&client, 2, host, send_input(&client, 2)); /* wrong direction */
    take_snapshot(&client, 14000, d);
    drop_snapshot(&client, 14001, host, d); /* duplicate */

    /* It refreshed the idle deadline. */
    CHECK(p2e_net_client_poll(&client, 14000 + P2E_NET_IDLE_MS - 1u, enqueue, &link) == P2E_NET_IGNORED);
    CHECK(client.phase == P2E_NET_ESTABLISHED);
    d = send_snapshot(&server, 2);
    drop_snapshot(&client, 14000 + P2E_NET_IDLE_MS, host, d);
}

/* The client applies the server's ACK-head rule: any sent sequence, however
 * many there have been, and across the wrap of its counter. */
static void test_client_receipts(void)
{
    P2eNetClient client;
    P2eNetServer server;
    P2eNetPacket p = {.kind = P2E_NET_ACK_ONLY, .ack = {.valid = 1}};
    Link link = {.destination = host};
    int i;
    establish(&client, &server);
    p.session = client.session;
    for (i = 0; i < 20; ++i) send_input(&client, 1);
    p.sequence = 1;
    p.ack.newest = 21;
    drop_client(&client, 2, host, encode(p));
    p.ack.newest = 20;
    consume(&client, 2, encode(p));

    client.next_sequence = UINT32_MAX;
    p.sequence = 2;
    p.ack.newest = UINT32_MAX;
    drop_client(&client, 3, host, encode(p));
    CHECK(decode(send_input(&client, 3)).sequence == UINT32_MAX);
    CHECK(client.sequence_wrapped && !client.next_sequence);
    consume(&client, 4, encode(p));
    CHECK(decode(send_input(&client, 4)).sequence == 0);
    p.sequence = 3; /* delayed across the wrap */
    consume(&client, 5, encode(p));
    p.sequence = 4;
    p.ack.newest = 0;
    consume(&client, 6, encode(p));
    p.sequence = 5;
    p.ack.newest = 1;
    drop_client(&client, 7, host, encode(p));
    p.ack.newest = UINT32_C(0x80000000);
    drop_client(&client, 8, host, encode(p));

    /* READY retries count towards the wrap too. */
    CHECK(p2e_net_client_start(&client, &host, NONCE, CONTENT, 0));
    CHECK(p2e_net_server_init(&server, 1, CONTENT, 60, 15));
    consume(&client, 0, reply(&server, 0, player, poll_client(&client, 0)));
    client.next_sequence = UINT32_MAX;
    CHECK(p2e_net_client_poll(&client, 0, enqueue, &link) == P2E_NET_SENT);
    CHECK(client.sequence_wrapped && !client.next_sequence);
}

/* A silent but established client keeps its slot with ACK_ONLY. */
static void test_keepalive(void)
{
    P2eNetClient client;
    P2eNetServer server;
    Link link = {.destination = host};
    Datagram d;
    CHECK(p2e_net_client_start(&client, &host, NONCE, CONTENT, 0));
    CHECK(p2e_net_client_keepalive(&client, 0, enqueue, &link) == P2E_NET_IGNORED && !link.calls);
    establish(&client, &server);
    CHECK(p2e_net_client_keepalive(&client, 10000, NULL, &link) == P2E_NET_IGNORED);
    CHECK(p2e_net_client_keepalive(&client, 10000, enqueue, &link) == P2E_NET_SENT && link.calls == 1);
    d = take(&link);
    CHECK(decode(d).kind == P2E_NET_ACK_ONLY && decode(d).session == client.session && decode(d).ack.valid);
    link.destination = player;
    CHECK(p2e_net_server_receive(&server, 10000, 0, &player, d.bytes, d.length, enqueue, &link) ==
          P2E_NET_CONSUMED);
    p2e_net_server_expire(&server, 10000 + P2E_NET_IDLE_MS - 1u);
    CHECK(server.slots[0].established);
    p2e_net_server_expire(&server, 10000 + P2E_NET_IDLE_MS);
    CHECK(!server.slots[0].session);
}

/* A 1.0 client is told, in 1.0, that this server is not for it, and nothing
 * else of its version is answered. */
static void test_old_version(void)
{
    P2eNetServer server, before;
    Link link = {.destination = player};
    Datagram hello, answer, bad;
    static const uint8_t old[44] = {'M', 'E', 'R', 'C', 1, 0, 1, 0, [24] = 16, [28] = 1, 2, 3, 4, 5, 6, 7, 8,
                                    [36] = 9, 9, 9, 9, 9, 9, 9, 9};
    static const uint8_t refused[40] = {'M', 'E', 'R', 'C', 1, 0, 3, 0, [24] = 12, [28] = 1, 2, 3, 4, 5, 6, 7, 8, 1};
    static const unsigned damage[] = {0, 4, 5, 6, 24, 25, 26, 27};
    unsigned i;
    CHECK(p2e_net_server_init(&server, 2, CONTENT, 60, 15));
    memcpy(&before, &server, sizeof before);
    memcpy(hello.bytes, old, sizeof old);
    hello.length = sizeof old;
    answer = reply(&server, 1, player, hello);
    CHECK(answer.length == sizeof refused && !memcmp(answer.bytes, refused, sizeof refused));
    CHECK(!memcmp(&before, &server, sizeof before));
    for (i = 0; i < sizeof damage / sizeof damage[0]; ++i) {
        bad = hello;
        bad.bytes[damage[i]] ^= 2;
        drop_server(&server, 1, player, bad);
    }
    bad = hello;
    --bad.length;
    drop_server(&server, 1, player, bad);
    CHECK(p2e_net_server_receive(&server, 1, 0, &player, hello.bytes, hello.length, enqueue, &link) ==
          P2E_NET_SENT && link.calls == 1);
}

int main(void)
{
    test_old_version();
    test_keepalive();
    test_game_receive_windows();
    test_game_input();
    test_game_snapshot();
    test_client_receipts();
    test_loss();
    test_validation();
    test_reordered_receipts();
    test_server_receipts();
    test_windows();
    test_half_open();
    test_pool();
    test_reject();
    test_blocked_hello();
    test_deadlines();
    printf("session passed, bytes: client %zu, slot %zu, server %zu\n",
           sizeof(P2eNetClient), sizeof(P2eNetSlot), sizeof(P2eNetServer));
    return 0;
}
