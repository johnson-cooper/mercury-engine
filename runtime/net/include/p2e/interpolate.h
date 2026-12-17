/* Drawing what moves between snapshots, a short delay behind them, so that 15
 * snapshots a second look like 60 frames. One's own actor is predicted instead
 * (p2e/predict.h).
 *
 * As p2e/netarena.h: no sockets, no clocks, no allocation, one caller. */
#ifndef P2E_INTERPOLATE_H
#define P2E_INTERPOLATE_H

#include "p2e/actors.h"
#include "p2e/net.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Ticks behind the newest snapshot: 133 ms, two snapshot intervals, so that one
 * lost snapshot does not stop what is drawn. */
#define P2E_INTERPOLATE_DELAY 8u
/* Snapshots kept: more than the delay spans. */
#define P2E_INTERPOLATE_SNAPSHOTS 8u
/* Something further apart than this a tick of the interval (24 units a second)
 * has been put somewhere else: it is not drawn on the way. */
#define P2E_INTERPOLATE_JUMP 0.4f
/* A render clock further off than this many ticks is set, not steered. */
#define P2E_INTERPOLATE_RESYNC 16
/* The clock counts in sixteenths of a tick, and runs at three to five quarters
 * of its rate while it closes on where it should be. */
#define P2E_INTERPOLATE_PARTS 16u

typedef struct P2eInterpolate {
    P2eNetWorldSnapshot ring[P2E_INTERPOLATE_SNAPSHOTS];
    uint8_t count, newest;
    uint32_t render; /* the tick drawn: a snapshot's next_tick at a whole one */
    uint8_t part;    /* and sixteenths of the way to the next */
    uint32_t since;  /* 60 Hz ticks since the newest arrived */
    /* Ticks that found nothing newer to draw towards, and clock settings. */
    uint32_t held, resyncs;
} P2eInterpolate;

void p2e_interpolate_reset(P2eInterpolate *interpolate);
/* Take a snapshot newer than all before. */
void p2e_interpolate_push(P2eInterpolate *interpolate, const P2eNetWorldSnapshot *snapshot);
/* Once per 60 Hz tick: move the render clock on, evenly where snapshots are
 * uneven, never back and never past the newest snapshot. */
void p2e_interpolate_advance(P2eInterpolate *interpolate);
/* The kept snapshots on either side of the render tick and how far between
 * them it is. 0 before the first snapshot. */
int p2e_interpolate_around(const P2eInterpolate *interpolate, const P2eNetWorldSnapshot **from,
                           const P2eNetWorldSnapshot **to, float *fraction);
/* Write the actors, but for slot `skip`, and the replicated entities (one bit
 * each in `replicated`; unlisted ones are as authored) into a client's world,
 * `fraction` of the way from `from` to `to`. With the same snapshot twice it is
 * that snapshot exactly. Matrices are left to the caller. */
void p2e_interpolate_write(P2eWorld *world, const uint8_t *replicated, const P2eNetWorldSnapshot *from,
                           const P2eNetWorldSnapshot *to, float fraction, uint32_t skip);

#ifdef __cplusplus
}
#endif
#endif
