#ifndef P2E_LOOPBACK_H
#define P2E_LOOPBACK_H

#include "p2e/net.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_NET_QUEUE_SLOTS 8u

/* Zero-initialize before use. Single-threaded, caller-owned. Use the same
 * directed queue for a send and the corresponding receive. Leave its fields
 * to the implementation and keep I/O buffers separate from queue storage. */
typedef struct P2eNetQueue {
    uint8_t data[P2E_NET_QUEUE_SLOTS][P2E_NET_MAX_BYTES];
    uint16_t lengths[P2E_NET_QUEUE_SLOTS];
    uint8_t head, count;
} P2eNetQueue;

typedef struct P2eNetLoopback {
    P2eNetQueue to_server, to_client;
} P2eNetLoopback;

typedef enum P2eNetResult {
    P2E_NET_OK,
    P2E_NET_INVALID,
    P2E_NET_TOO_LARGE,
    P2E_NET_FULL,
    P2E_NET_EMPTY,
    P2E_NET_SHORT_BUFFER
} P2eNetResult;

/* Copies opaque datagrams of 1 through P2E_NET_MAX_BYTES bytes. Neither
 * operation waits or changes the queue on failure. Receive sets *length on
 * OK or SHORT_BUFFER, and copies bytes only on OK. */
P2eNetResult p2e_net_send(P2eNetQueue *queue, const uint8_t *data, size_t length);
P2eNetResult p2e_net_receive(P2eNetQueue *queue, uint8_t *data, size_t capacity, size_t *length);

#ifdef __cplusplus
}
#endif
#endif
