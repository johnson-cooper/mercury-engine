#include "p2e/net.h"

/* Bit zero represents newest - 1. Never shift a 32-bit word by 32. */
static uint32_t history_bit(uint32_t age)
{
    return age >= 1 && age <= 32 ? UINT32_C(1) << (age - 1) : 0;
}

int p2e_net_acked(const P2eNetWindow *ack, uint32_t sequence)
{
    return ack->valid && (ack->newest == sequence ||
                          (ack->history & history_bit(ack->newest - sequence)) != 0);
}

P2eNetReceipt p2e_net_record(P2eNetWindow *window, uint32_t sequence)
{
    uint32_t delta;
    if (!window->valid) {
        window->valid = 1;
        window->newest = sequence;
        window->history = 0;
        return P2E_NET_ACCEPTED;
    }
    delta = sequence - window->newest;
    if (delta == 0) return P2E_NET_DUPLICATE;
    if (delta == UINT32_C(0x80000000)) return P2E_NET_AMBIGUOUS;
    if (delta > UINT32_C(0x80000000)) {
        uint32_t bit = history_bit(window->newest - sequence);
        if (!bit) return P2E_NET_STALE;
        if (window->history & bit) return P2E_NET_DUPLICATE;
        window->history |= bit;
    } else {
        window->history = (delta < 32 ? window->history << delta : 0) | history_bit(delta);
        window->newest = sequence;
    }
    return P2E_NET_ACCEPTED;
}
