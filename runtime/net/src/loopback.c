#include "p2e/loopback.h"

#include <string.h>

P2eNetResult p2e_net_send(P2eNetQueue *queue, const uint8_t *data, size_t length)
{
    unsigned tail;
    if (!queue || !data || !length) return P2E_NET_INVALID;
    if (length > P2E_NET_MAX_BYTES) return P2E_NET_TOO_LARGE;
    if (queue->count == P2E_NET_QUEUE_SLOTS) return P2E_NET_FULL;
    tail = (queue->head + queue->count) % P2E_NET_QUEUE_SLOTS;
    memcpy(queue->data[tail], data, length);
    queue->lengths[tail] = (uint16_t)length;
    ++queue->count;
    return P2E_NET_OK;
}

P2eNetResult p2e_net_receive(P2eNetQueue *queue, uint8_t *data, size_t capacity, size_t *length)
{
    if (!queue || !data || !length) return P2E_NET_INVALID;
    if (!queue->count) return P2E_NET_EMPTY;
    *length = queue->lengths[queue->head];
    if (capacity < *length) return P2E_NET_SHORT_BUFFER;
    memcpy(data, queue->data[queue->head], *length);
    queue->head = (uint8_t)((queue->head + 1u) % P2E_NET_QUEUE_SLOTS);
    --queue->count;
    return P2E_NET_OK;
}
