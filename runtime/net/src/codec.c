#include "p2e/net.h"

#include <string.h>

static uint32_t read32(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t read64(const uint8_t *p)
{
    return read32(p) | ((uint64_t)read32(p + 4) << 32);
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

/* Check the exact size for the kind before any body access. */
static size_t packet_size(uint8_t kind)
{
    switch (kind) {
    case P2E_NET_HELLO: return P2E_NET_HEADER_BYTES + 16;
    case P2E_NET_WELCOME: return P2E_NET_HEADER_BYTES + 24;
    case P2E_NET_REJECT: return P2E_NET_HEADER_BYTES + 12;
    case P2E_NET_ACK_ONLY:
    case P2E_NET_READY: return P2E_NET_HEADER_BYTES;
    default: return 0;
    }
}

static int valid_fields(const P2eNetPacket *p)
{
    int established = p->kind == P2E_NET_ACK_ONLY || p->kind == P2E_NET_READY;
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
    return !p->server_tick && !p->player_slot && !p->simulation_hz && !p->snapshot_hz;
}

size_t p2e_net_encode(const P2eNetPacket *p, uint8_t *data, size_t capacity)
{
    size_t length;
    uint8_t *body;
    if (!p || !data) return 0;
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
    }
    return length;
}

int p2e_net_decode(P2eNetPacket *packet, const uint8_t *data, size_t length)
{
    P2eNetPacket p = {0};
    const uint8_t *body;
    if (!packet || !data || length < P2E_NET_HEADER_BYTES || length > P2E_NET_MAX_BYTES) return 0;
    if (memcmp(data, "MERC", 4) || data[4] != 1 || data[5] != 0) return 0;
    p.kind = data[6];
    if (length != packet_size(p.kind) || read32(data + 24) != length - P2E_NET_HEADER_BYTES)
        return 0;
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
    }
    if (!valid_fields(&p)) return 0;
    *packet = p;
    return 1;
}
