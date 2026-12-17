#include "p2e/session.h"

#include <string.h>

static int same_peer(const P2eUdpEndpoint *a, const P2eUdpEndpoint *b)
{
    return a->port == b->port && !memcmp(a->address, b->address, sizeof a->address);
}

static P2eNetAction emit(const P2eNetPacket *packet, const P2eUdpEndpoint *peer,
                         P2eNetSend send, void *context)
{
    uint8_t bytes[P2E_NET_MAX_BYTES]; /* WORLD_SNAPSHOT is the largest */
    size_t length = p2e_net_encode(packet, bytes, sizeof bytes);
    return length && send(context, peer, bytes, length) ? P2E_NET_SENT : P2E_NET_SEND_FAILED;
}

int p2e_net_client_start(P2eNetClient *client, const P2eUdpEndpoint *peer,
                         uint64_t nonce, uint64_t fingerprint, uint64_t now_ms)
{
    P2eNetClient attempt = {0};
    if (!client || !peer || !peer->port || !nonce) return 0;
    attempt.peer = *peer;
    attempt.nonce = nonce;
    attempt.fingerprint = fingerprint;
    attempt.phase = P2E_NET_WAIT_WELCOME;
    attempt.phase_ms = now_ms;
    *client = attempt;
    return 1;
}

/* Whether an ACK head names a sequence this side can have sent. Before wrap,
 * the prefix check also rejects every receipt when nothing has left. Across
 * wrap, allow delayed receipts in the unambiguous past. */
static int was_sent(uint32_t next_sequence, int wrapped, uint32_t head)
{
    uint32_t newest = next_sequence - 1u;
    if (!wrapped && head >= next_sequence) return 0;
    return newest - head < UINT32_C(0x80000000);
}

static void advance(uint32_t *next_sequence, uint8_t *wrapped)
{
    if (!++*next_sequence) *wrapped = 1;
}

static int client_expired(const P2eNetClient *client, uint64_t now_ms)
{
    uint64_t elapsed = now_ms - client->phase_ms;
    if (client->phase == P2E_NET_ESTABLISHED) return elapsed >= P2E_NET_IDLE_MS;
    return (client->phase == P2E_NET_WAIT_WELCOME || client->phase == P2E_NET_WAIT_ACK) &&
           elapsed >= P2E_NET_PHASE_MS;
}

P2eNetAction p2e_net_client_poll(P2eNetClient *client, uint64_t now_ms,
                                 P2eNetSend send, void *context)
{
    P2eNetPacket packet = {0};
    P2eNetAction result;
    if (!client || !send) return P2E_NET_IGNORED;
    if (client_expired(client, now_ms)) client->phase = P2E_NET_EXPIRED;
    if (client->phase != P2E_NET_WAIT_WELCOME && client->phase != P2E_NET_WAIT_ACK)
        return P2E_NET_IGNORED;
    if (client->tries >= P2E_NET_MAX_TRIES) return P2E_NET_IGNORED;
    if (client->tries && now_ms - client->last_try_ms < (P2E_NET_RETRY_MS << (client->tries - 1)))
        return P2E_NET_IGNORED;

    if (client->phase == P2E_NET_WAIT_WELCOME) {
        packet.kind = P2E_NET_HELLO;
        packet.nonce = client->nonce;
        packet.fingerprint = client->fingerprint;
    } else {
        packet.kind = P2E_NET_READY;
        packet.session = client->session;
        packet.sequence = client->next_sequence;
    }
    client->last_try_ms = now_ms;
    ++client->tries;
    result = emit(&packet, &client->peer, send, context);
    if (result == P2E_NET_SENT) {
        if (packet.kind == P2E_NET_HELLO) client->hello_sent = 1;
        else advance(&client->next_sequence, &client->sequence_wrapped);
    }
    return result;
}

static P2eNetAction client_receive(P2eNetClient *client, uint64_t now_ms, const P2eUdpEndpoint *peer,
                                   const uint8_t *data, size_t length, P2eNetSnapshot *snapshot,
                                   P2eNetWorldSnapshot *world, P2eNetParty *party)
{
    P2eNetPacket packet;
    if (!client || !peer || !same_peer(&client->peer, peer) || client_expired(client, now_ms) ||
        !p2e_net_decode(&packet, data, length)) return P2E_NET_IGNORED;

    if (client->phase == P2E_NET_WAIT_WELCOME) {
        if (!client->hello_sent || packet.nonce != client->nonce) return P2E_NET_IGNORED;
        if (packet.kind == P2E_NET_REJECT) {
            client->phase = P2E_NET_REJECTED;
            client->reason = packet.reason;
            return P2E_NET_CONSUMED;
        }
        if (packet.kind != P2E_NET_WELCOME || packet.fingerprint != client->fingerprint)
            return P2E_NET_IGNORED;
        client->session = packet.session;
        client->server_tick = packet.server_tick;
        client->player_slot = packet.player_slot;
        client->simulation_hz = packet.simulation_hz;
        client->snapshot_hz = packet.snapshot_hz;
        client->phase = P2E_NET_WAIT_ACK;
        client->phase_ms = now_ms;
        client->tries = 0;
        return P2E_NET_CONSUMED;
    }

    if ((client->phase == P2E_NET_WAIT_ACK || client->phase == P2E_NET_ESTABLISHED) &&
        packet.kind == P2E_NET_ACK_ONLY && packet.session == client->session) {
        /* The head itself must name a sent packet, regardless of history. */
        if (!was_sent(client->next_sequence, client->sequence_wrapped, packet.ack.newest))
            return P2E_NET_IGNORED;
        if (p2e_net_record(&client->received, packet.sequence) != P2E_NET_ACCEPTED)
            return P2E_NET_IGNORED;
        client->phase = P2E_NET_ESTABLISHED;
        client->phase_ms = now_ms;
        return P2E_NET_CONSUMED;
    }

    if (((snapshot && packet.kind == P2E_NET_SNAPSHOT) || (world && packet.kind == P2E_NET_WORLD_SNAPSHOT) ||
         (party && packet.kind == P2E_NET_PARTY_SNAPSHOT)) &&
        client->phase == P2E_NET_ESTABLISHED && packet.session == client->session) {
        if (packet.ack.valid &&
            !was_sent(client->next_sequence, client->sequence_wrapped, packet.ack.newest))
            return P2E_NET_IGNORED;
        if (p2e_net_record(&client->received, packet.sequence) != P2E_NET_ACCEPTED)
            return P2E_NET_IGNORED;
        client->phase_ms = now_ms;
        client->snapshot_ack = packet.ack;
        if (snapshot) *snapshot = packet.game.snapshot;
        else if (world) *world = packet.game.world;
        else *party = packet.game.party;
        return P2E_NET_DELIVERED;
    }
    return P2E_NET_IGNORED;
}

P2eNetAction p2e_net_client_receive(P2eNetClient *client, uint64_t now_ms,
                                    const P2eUdpEndpoint *peer, const uint8_t *data, size_t length)
{
    return client_receive(client, now_ms, peer, data, length, NULL, NULL, NULL);
}

P2eNetAction p2e_net_client_receive_snapshot(P2eNetClient *client, uint64_t now_ms,
                                             const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                             P2eNetSnapshot *snapshot)
{
    if (!snapshot) return P2E_NET_IGNORED;
    return client_receive(client, now_ms, peer, data, length, snapshot, NULL, NULL);
}

P2eNetAction p2e_net_client_receive_world(P2eNetClient *client, uint64_t now_ms,
                                          const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                          P2eNetWorldSnapshot *world)
{
    if (!world) return P2E_NET_IGNORED;
    return client_receive(client, now_ms, peer, data, length, NULL, world, NULL);
}

P2eNetAction p2e_net_client_receive_party(P2eNetClient *client, uint64_t now_ms,
                                          const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                          P2eNetParty *party)
{
    if (!party) return P2E_NET_IGNORED;
    return client_receive(client, now_ms, peer, data, length, NULL, NULL, party);
}

P2eNetAction p2e_net_client_send(P2eNetClient *client, uint64_t now_ms, const P2eNetInput *input,
                                 P2eNetSend send, void *context)
{
    P2eNetPacket packet = {0};
    P2eNetAction result;
    if (!client || !input || !send) return P2E_NET_IGNORED;
    if (client_expired(client, now_ms)) client->phase = P2E_NET_EXPIRED;
    if (client->phase != P2E_NET_ESTABLISHED) return P2E_NET_IGNORED;
    packet.kind = P2E_NET_INPUT;
    packet.session = client->session;
    packet.sequence = client->next_sequence;
    packet.ack = client->received;
    packet.game.input = *input;
    result = emit(&packet, &client->peer, send, context);
    if (result == P2E_NET_SENT) advance(&client->next_sequence, &client->sequence_wrapped);
    return result;
}

P2eNetAction p2e_net_client_keepalive(P2eNetClient *client, uint64_t now_ms,
                                      P2eNetSend send, void *context)
{
    P2eNetPacket packet = {0};
    P2eNetAction result;
    if (!client || !send) return P2E_NET_IGNORED;
    if (client_expired(client, now_ms)) client->phase = P2E_NET_EXPIRED;
    if (client->phase != P2E_NET_ESTABLISHED) return P2E_NET_IGNORED;
    packet.kind = P2E_NET_ACK_ONLY;
    packet.session = client->session;
    packet.sequence = client->next_sequence;
    packet.ack = client->received;
    result = emit(&packet, &client->peer, send, context);
    if (result == P2E_NET_SENT) advance(&client->next_sequence, &client->sequence_wrapped);
    return result;
}

int p2e_net_server_init(P2eNetServer *server, unsigned capacity, uint64_t fingerprint,
                        unsigned simulation_hz, unsigned snapshot_hz)
{
    if (!server || !capacity || capacity > P2E_NET_MAX_SLOTS ||
        !snapshot_hz || snapshot_hz > simulation_hz || simulation_hz > 60) return 0;
    memset(server, 0, sizeof *server);
    server->capacity = (uint8_t)capacity;
    server->fingerprint = fingerprint;
    server->simulation_hz = (uint8_t)simulation_hz;
    server->snapshot_hz = (uint8_t)snapshot_hz;
    server->next_session = 1;
    return 1;
}

static int live(const P2eNetServer *server, const P2eNetSlot *slot, uint64_t now_ms)
{
    const uint32_t idle = server->idle_ms ? server->idle_ms : P2E_NET_IDLE_MS;
    return slot->session && now_ms - slot->last_ms < (slot->established ? idle : P2E_NET_PENDING_MS);
}

void p2e_net_server_expire(P2eNetServer *server, uint64_t now_ms)
{
    unsigned i;
    if (!server) return;
    for (i = 0; i < server->capacity; ++i) {
        P2eNetSlot *slot = &server->slots[i];
        if (slot->session && !live(server, slot, now_ms)) memset(slot, 0, sizeof *slot);
    }
}

/* At most capacity occupied values, including any expired but unswept
 * entries. Test one more nonzero candidate to cover wrap and collisions. */
static uint32_t allocate_id(P2eNetServer *server)
{
    unsigned n, i;
    for (n = 0; n <= server->capacity; ++n) {
        uint32_t id = server->next_session++;
        if (!server->next_session) server->next_session = 1;
        for (i = 0; i < server->capacity; ++i)
            if (server->slots[i].session == id) break;
        if (i == server->capacity) return id;
    }
    return 0;
}

static P2eNetAction hello(P2eNetServer *server, uint64_t now_ms, uint32_t tick,
                          const P2eUdpEndpoint *peer, const P2eNetPacket *request,
                          P2eNetSend send, void *context)
{
    P2eNetPacket reply = {0};
    P2eNetSlot *slot = NULL;
    unsigned i;
    reply.kind = P2E_NET_REJECT;
    reply.nonce = request->nonce;
    if (request->fingerprint != server->fingerprint) {
        reply.reason = P2E_NET_CONTENT_MISMATCH;
        return emit(&reply, peer, send, context);
    }

    /* Keep looking for the bound endpoint even after finding a hole. */
    for (i = 0; i < server->capacity; ++i) {
        P2eNetSlot *candidate = &server->slots[i];
        if (!live(server, candidate, now_ms)) {
            if (!slot) slot = candidate;
        } else if (same_peer(&candidate->peer, peer)) {
            slot = candidate->nonce == request->nonce ? candidate : NULL;
            break;
        }
    }
    if (!slot) {
        reply.reason = P2E_NET_CAPACITY_UNAVAILABLE;
        return emit(&reply, peer, send, context);
    }
    if (!live(server, slot, now_ms)) {
        P2eNetSlot pending = {0};
        pending.session = allocate_id(server);
        if (!pending.session) return P2E_NET_IGNORED;
        pending.peer = *peer;
        pending.nonce = request->nonce;
        pending.server_tick = tick;
        pending.last_ms = now_ms;
        *slot = pending;
    }

    /* The cached fields and immutable server settings reproduce the original
     * bytes, including the old tick, without another byte buffer per peer. */
    reply.kind = P2E_NET_WELCOME;
    reply.session = slot->session;
    reply.fingerprint = server->fingerprint;
    reply.server_tick = slot->server_tick;
    reply.player_slot = (uint8_t)(slot - server->slots);
    reply.simulation_hz = server->simulation_hz;
    reply.snapshot_hz = server->snapshot_hz;
    return emit(&reply, peer, send, context);
}

/* A 1.0 client would time out against silence. Tell it, in its own version,
 * that this server is not for it: REJECT with the reason it knows for "another
 * game". The reply is smaller than the request. */
static P2eNetAction refuse_version_1(const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                     P2eNetSend send, void *context)
{
    enum { HELLO_BYTES = P2E_NET_HEADER_BYTES + 16, REJECT_BYTES = P2E_NET_HEADER_BYTES + 12 };
    uint8_t reply[REJECT_BYTES] = {'M', 'E', 'R', 'C', 1, 0, P2E_NET_REJECT};
    if (!data || length != HELLO_BYTES || memcmp(data, "MERC", 4) || data[4] != 1 || data[5] != 0 ||
        data[6] != P2E_NET_HELLO || data[24] != 16 || data[25] || data[26] || data[27]) return P2E_NET_IGNORED;
    reply[24] = REJECT_BYTES - P2E_NET_HEADER_BYTES;
    memcpy(reply + P2E_NET_HEADER_BYTES, data + P2E_NET_HEADER_BYTES, 8); /* the nonce */
    reply[P2E_NET_HEADER_BYTES + 8] = P2E_NET_CONTENT_MISMATCH;
    return send(context, peer, reply, sizeof reply) ? P2E_NET_SENT : P2E_NET_SEND_FAILED;
}

static P2eNetAction server_receive(P2eNetServer *server, uint64_t now_ms, uint32_t tick,
                                   const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                   P2eNetSend send, void *context,
                                   unsigned *input_slot, P2eNetInput *input)
{
    P2eNetPacket packet;
    unsigned i;
    if (!server || !server->capacity || !peer || !peer->port || !send) return P2E_NET_IGNORED;
    if (!p2e_net_decode(&packet, data, length)) return refuse_version_1(peer, data, length, send, context);
    if (packet.kind == P2E_NET_HELLO) return hello(server, now_ms, tick, peer, &packet, send, context);
    if (packet.kind != P2E_NET_READY && packet.kind != P2E_NET_ACK_ONLY &&
        !(input && packet.kind == P2E_NET_INPUT)) return P2E_NET_IGNORED;
    for (i = 0; i < server->capacity; ++i) {
        P2eNetSlot *slot = &server->slots[i];
        P2eNetPacket reply = {0};
        P2eNetAction result;
        if (slot->session != packet.session || !same_peer(&slot->peer, peer) || !live(server, slot, now_ms))
            continue;
        if (!slot->established && packet.kind != P2E_NET_READY) return P2E_NET_IGNORED;
        if (packet.ack.valid &&
            !was_sent(slot->next_sequence, slot->sequence_wrapped, packet.ack.newest))
            return P2E_NET_IGNORED;
        if (p2e_net_record(&slot->received, packet.sequence) != P2E_NET_ACCEPTED)
            return P2E_NET_IGNORED;
        slot->last_ms = now_ms;
        if (packet.kind == P2E_NET_ACK_ONLY) return P2E_NET_CONSUMED;
        if (packet.kind == P2E_NET_INPUT) {
            slot->input_ack = packet.ack;
            *input_slot = i;
            *input = packet.game.input;
            return P2E_NET_DELIVERED;
        }
        slot->established = 1;
        reply.kind = P2E_NET_ACK_ONLY;
        reply.session = slot->session;
        reply.sequence = slot->next_sequence;
        reply.ack = slot->received;
        result = emit(&reply, peer, send, context);
        if (result == P2E_NET_SENT) advance(&slot->next_sequence, &slot->sequence_wrapped);
        return result;
    }
    return P2E_NET_IGNORED;
}

P2eNetAction p2e_net_server_receive(P2eNetServer *server, uint64_t now_ms, uint32_t tick,
                                    const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                    P2eNetSend send, void *context)
{
    return server_receive(server, now_ms, tick, peer, data, length, send, context, NULL, NULL);
}

P2eNetAction p2e_net_server_receive_input(P2eNetServer *server, uint64_t now_ms, uint32_t tick,
                                          const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                          P2eNetSend send, void *context,
                                          unsigned *slot, P2eNetInput *input)
{
    if (!slot || !input) return P2E_NET_IGNORED;
    return server_receive(server, now_ms, tick, peer, data, length, send, context, slot, input);
}

/* Fill the header fields of a message for an established, live slot and send
 * it. The caller set the kind and the body. */
static P2eNetAction send_to_slot(P2eNetServer *server, uint64_t now_ms, unsigned slot, P2eNetPacket *packet,
                                 P2eNetSend send, void *context)
{
    P2eNetSlot *to;
    P2eNetAction result;
    if (!server || !send || slot >= server->capacity) return P2E_NET_IGNORED;
    to = &server->slots[slot];
    if (!to->established || !live(server, to, now_ms)) return P2E_NET_IGNORED;
    packet->session = to->session;
    packet->sequence = to->next_sequence;
    packet->ack = to->received;
    result = emit(packet, &to->peer, send, context);
    if (result == P2E_NET_SENT) advance(&to->next_sequence, &to->sequence_wrapped);
    return result;
}

P2eNetAction p2e_net_server_send(P2eNetServer *server, uint64_t now_ms, unsigned slot,
                                 const P2eNetSnapshot *snapshot, P2eNetSend send, void *context)
{
    P2eNetPacket packet = {0};
    if (!snapshot) return P2E_NET_IGNORED;
    packet.kind = P2E_NET_SNAPSHOT;
    packet.game.snapshot = *snapshot;
    return send_to_slot(server, now_ms, slot, &packet, send, context);
}

P2eNetAction p2e_net_server_send_world(P2eNetServer *server, uint64_t now_ms, unsigned slot,
                                       const P2eNetWorldSnapshot *world, P2eNetSend send, void *context)
{
    P2eNetPacket packet = {0};
    if (!world) return P2E_NET_IGNORED;
    packet.kind = P2E_NET_WORLD_SNAPSHOT;
    packet.game.world = *world;
    return send_to_slot(server, now_ms, slot, &packet, send, context);
}

P2eNetAction p2e_net_server_send_party(P2eNetServer *server, uint64_t now_ms, unsigned slot,
                                       const P2eNetParty *party, P2eNetSend send, void *context)
{
    P2eNetPacket packet = {0};
    if (!party) return P2E_NET_IGNORED;
    packet.kind = P2E_NET_PARTY_SNAPSHOT;
    packet.game.party = *party;
    return send_to_slot(server, now_ms, slot, &packet, send, context);
}
