// The game as a client of a dedicated server, the arena's, the networked race's
// or the two-player party game's, over the Ethernet adapter (docs/MULTIPLAYER.md). Only in a
// build with the network feature. The main thread alone calls these.
#ifndef PS2_NETWORK_H
#define PS2_NETWORK_H

#include "../ee/p2e_features.h"
#if P2E_FEATURE_NETWORK
#include "p2e/netparty.h"
#include "p2e/netplay.h"
#if P2E_NET_RACE
#include "p2e/netrace.h"
#elif P2E_FEATURE_3D
#include "p2e/netarena.h"
#endif

// Once, with the startup scene's group loaded: the world becomes the client's
// view of that scene, and NETWORK.CFG is read. A non-null return is terminal.
const char *network_init(const P2ePak *pak, P2eWorld *world, void *arena, size_t arena_size);
// Once per displayed frame, before the ticks: the adapter, the link and the
// address, what has arrived, the retry button and the message on screen.
// Returns 1 when it stopped to start the adapter: that is not game time.
int network_frame(P2eWorld *world, unsigned buttons);
// The scene the server has moved on to, which the caller loads as it would
// any other, or P2E_NONE. Then network_entered for the world it started.
uint32_t network_scene(void);
void network_entered(P2eWorld *world);
// Once per 60 Hz step, in place of p2e_world_update.
void network_tick(P2eWorld *world, const P2eInput *input);
// For the test drivers; never NULL.
const P2eNetPlay *network_play(void);
// The pad as INPUT carries it. In a file of its own, so that a test driver can
// wrap it and hold buttons of its own.
P2eNetInputSample network_held(P2eWorld *world, const P2eInput *input);
#endif

#endif
