// The game as a client of the arena server, over the Ethernet adapter
// (docs/MULTIPLAYER.md). Only in a build with the network feature. The main
// thread alone calls these.
#ifndef PS2_NETWORK_H
#define PS2_NETWORK_H

#include "../ee/p2e_features.h"
#if P2E_FEATURE_NETWORK
#include "p2e/netplay.h"

// Once, with the startup scene's group loaded: the world becomes the client's
// view of that scene, and NETWORK.CFG is read. A non-null return is terminal.
const char *network_init(const P2ePak *pak, P2eWorld *world, void *arena, size_t arena_size);
// Once per displayed frame, before the ticks: the adapter, the link and the
// address, what has arrived, the retry button and the message on screen.
// Returns 1 when it stopped to start the adapter: that is not game time.
int network_frame(P2eWorld *world, unsigned buttons);
// Once per 60 Hz step, in place of p2e_world_update.
void network_tick(P2eWorld *world, const P2eInput *input);
// For the test drivers; never NULL.
const P2eNetPlay *network_play(void);
// The pad as INPUT carries it. In a file of its own, so that a test driver can
// wrap it and hold buttons of its own.
P2eNetInputSample network_held(P2eWorld *world, const P2eInput *input);
#endif

#endif
