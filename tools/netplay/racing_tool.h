/* What the racing server and its clients write for the state checks of the long and the hostile runs
 * (tools/netplay/soak.mjs, hostile.mjs): the snapshot of a tick, in the same words on both sides. The
 * server writes the one it publishes, a client the newest it took, so that equal lines mean that what
 * was sent is what arrived. A block runs from "final tick" to "entities". Host only. */
#ifndef P2E_NETPLAY_RACING_TOOL_H
#define P2E_NETPLAY_RACING_TOOL_H

#include <stdio.h>

#include "p2e/netrace.h"

static void racing_write_snapshot(FILE *out, const P2eNetRace *race)
{
    unsigned n;
    fprintf(out, "final tick %lu\n", (unsigned long)race->next_tick);
    fprintf(out, "match state %u seated %u ready %u seconds %u laps %u\n", (unsigned)race->match.state,
            (unsigned)race->match.seated, (unsigned)race->match.ready, (unsigned)race->match.seconds,
            (unsigned)race->laps);
    for (n = 0; n < race->car_count; ++n) {
        const P2eNetRaceCar *c = &race->cars[n];
        fprintf(out, "car %u at %.6g %.6g %.6g velocity %.6g %.6g %.6g yaw %.6g up %d %d %d lap %u checkpoint %u "
                     "place %u flags %u serial %u finish %lu race %lu\n", n, (double)c->position[0],
                (double)c->position[1], (double)c->position[2], (double)c->velocity[0], (double)c->velocity[1],
                (double)c->velocity[2], (double)c->yaw, (int)c->up[0], (int)c->up[1], (int)c->up[2],
                (unsigned)c->lap, (unsigned)c->checkpoint, (unsigned)c->place, (unsigned)c->flags,
                (unsigned)c->serial, (unsigned long)c->finish_steps, (unsigned long)c->race_steps);
    }
    fprintf(out, "entities %u\n", (unsigned)race->car_count);
}

#endif
