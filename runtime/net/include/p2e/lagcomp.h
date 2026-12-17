/* Lag compensation for an authoritative server: a bounded history of the boxes
 * a shot tests, and a shot judged where they were when the shooter saw them.
 * No allocation; one caller owns the object.
 *
 * A command says how far behind its own tick the sender was looking
 * (P2eNetInput.view_lag). The server takes that only within what the same
 * datagram's ACK allows: no later than the snapshot acknowledged, and no more
 * than P2E_LAG_SLACK_TICKS before it. It then rewinds at most
 * P2E_LAG_LIMIT_TICKS from the tick the shot is fired at. A box is posed as a
 * client draws it: blended between the two snapshot ticks around that moment.
 * Geometry and boxes nobody can shoot block both as they were and as they are
 * (p2e_hitscan_posed), so no rewind lets a shot through a wall. A target that
 * has died, respawned or been put elsewhere since is not there to be hit. */
#ifndef P2E_LAGCOMP_H
#define P2E_LAGCOMP_H

#include "p2e/actors.h"
#include "p2e/game.h"
#include "p2e/net.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_LAG_LIMIT_TICKS 30u /* 500 ms at 60 Hz: the most a shot is rewound */
#define P2E_LAG_SLACK_TICKS 16u /* behind the snapshot acknowledged */
#define P2E_LAG_HISTORY 64u     /* ticks kept; a power of two past the limit */
#define P2E_LAG_BOXES 48u       /* shootable and blocking boxes followed */
#define P2E_LAG_SENT 32u        /* snapshots remembered for each slot, a power of two */

typedef struct P2eLagBox {
    float lo[3], hi[3];
    uint16_t life; /* changes when it comes back or jumps */
    uint8_t present;
} P2eLagBox;

typedef struct P2eLagRecord {
    uint32_t tick; /* the state after tick - 1, as a snapshot's next_tick */
    uint32_t count; /* boxes followed then; 0 for no record */
    P2eLagBox box[P2E_LAG_BOXES];
} P2eLagRecord;

typedef struct P2eLagStats {
    uint32_t shots;      /* judged for a person */
    uint32_t rewound;    /* of those, against the past */
    uint32_t limited;    /* rewinds cut to the limit */
    uint32_t most_ticks; /* the longest rewind used */
    uint32_t omitted;    /* boxes past P2E_LAG_BOXES, not rewound */
} P2eLagStats;

typedef struct P2eLagComp {
    P2eLagRecord record[P2E_LAG_HISTORY]; /* by tick */
    uint16_t box[P2E_LAG_BOXES];          /* world box index of each followed */
    uint32_t count, newest;
    uint32_t sent_sequence[P2E_ACTOR_SLOTS][P2E_LAG_SENT], sent_tick[P2E_ACTOR_SLOTS][P2E_LAG_SENT];
    uint32_t sent_known[P2E_ACTOR_SLOTS]; /* a bit per entry */
    P2eLagStats stats;
    uint8_t off; /* nonzero: every shot is judged at the present */
} P2eLagComp;

/* Forget the history, as for a new scene. The snapshots sent are kept. */
void p2e_lag_reset(P2eLagComp *lag);
/* Keep the boxes as they are after a step; `next_tick` as in the snapshot. */
void p2e_lag_record(P2eLagComp *lag, const P2eWorld *world, uint32_t next_tick);
/* The snapshot of `next_tick` went to `slot` as datagram `sequence`. */
void p2e_lag_sent(P2eLagComp *lag, unsigned slot, uint32_t sequence, uint32_t next_tick);
/* The view_lag to believe for a delivered INPUT: its claim held to what `ack`
 * allows. 0, no rewind, without a claim or a recognised ACK. */
uint8_t p2e_lag_claim(const P2eLagComp *lag, unsigned slot, const P2eNetInput *input, const P2eNetWindow *ack);
/* A shot fired while `world` steps tick `tick` by someone whose command looked
 * `behind` ticks back. As p2e_hitscan. */
P2eQueryResult p2e_lag_hitscan(P2eLagComp *lag, const P2eWorld *world, uint32_t tick, uint32_t behind,
                               const float origin[3], const float direction[3], float reach, uint32_t ignore,
                               P2eShot *shot);

#ifdef __cplusplus
}
#endif
#endif
