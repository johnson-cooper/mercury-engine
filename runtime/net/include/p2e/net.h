/* Mercury 1.0 datagrams. See docs/NETWORK_PROTOCOL.md for the wire format. */
#ifndef P2E_NET_H
#define P2E_NET_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_NET_HEADER_BYTES 28u
#define P2E_NET_MAX_BYTES 1200u

enum {
    P2E_NET_HELLO = 1,
    P2E_NET_WELCOME = 2,
    P2E_NET_REJECT = 3,
    P2E_NET_ACK_ONLY = 4,
    P2E_NET_READY = 5
};

enum { P2E_NET_CONTENT_MISMATCH = 1, P2E_NET_CAPACITY_UNAVAILABLE = 2 };

/* Zero-initialize one window per direction per session. Copy the receive
 * window into an outgoing packet's ack to report receipt. */
typedef struct P2eNetWindow {
    uint32_t newest, history;
    uint8_t valid; /* 0 or 1, independent of whether newest is zero */
} P2eNetWindow;

typedef enum P2eNetReceipt {
    P2E_NET_ACCEPTED,
    P2E_NET_DUPLICATE,
    P2E_NET_STALE,
    P2E_NET_AMBIGUOUS
} P2eNetReceipt;

/* Call only after session and endpoint checks. Only ACCEPTED changes the window. */
P2eNetReceipt p2e_net_record(P2eNetWindow *window, uint32_t sequence);
int p2e_net_acked(const P2eNetWindow *ack, uint32_t sequence);

/* Zero-initialize before filling. Fields absent for this kind must stay zero. */
typedef struct P2eNetPacket {
    uint64_t nonce, fingerprint;
    uint32_t session, sequence;
    P2eNetWindow ack;
    uint32_t server_tick;
    uint8_t kind, player_slot, simulation_hz, snapshot_hz, reason;
} P2eNetPacket;

/* Caller-owned, disjoint packet and byte buffers. Bytes may be unaligned.
 * Encode returns bytes written, decode returns 1 on success. Both return 0
 * and leave output unchanged on failure. Pass the complete datagram length
 * after ruling out transport truncation. Decode checks wire validity only. */
size_t p2e_net_encode(const P2eNetPacket *packet, uint8_t *data, size_t capacity);
int p2e_net_decode(P2eNetPacket *packet, const uint8_t *data, size_t length);

#ifdef __cplusplus
}
#endif
#endif
