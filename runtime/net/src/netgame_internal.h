/* What the two netgame profiles (2D actors, the arena) share: the server's
 * command queue of a slot and the client's command clock. */
#ifndef P2E_NETGAME_INTERNAL_H
#define P2E_NETGAME_INTERNAL_H

#include "p2e/netgame.h"

/* A new holder, or none (0), starts with an empty queue and a neutral state. */
void p2e_netgame_slot_session(P2eNetGameSlot *slot, uint32_t session);
/* Queue a delivered INPUT against the next tick to simulate. */
void p2e_netgame_slot_input(P2eNetGameSlot *slot, uint32_t next_tick, const P2eNetInput *input);
/* A wire sample as the runtime takes it. */
void p2e_netgame_input(const P2eNetInputSample *sample, P2eInput *input);
/* The held state of a held slot for `tick`, by the repeat and neutral rules. */
void p2e_netgame_slot_command(P2eNetGameSlot *slot, uint32_t tick, P2eInput *input);
/* Whether a snapshot of `next_tick` is newer than the last taken; counts a
 * stale one. */
int p2e_netgame_client_newer(P2eNetGameClient *client, uint32_t next_tick);
/* Take that snapshot's timing: the round trip from `ack` (may be NULL) and the
 * command clock. */
void p2e_netgame_client_advance(P2eNetGameClient *client, uint32_t next_tick, const P2eNetWindow *ack);

#endif
