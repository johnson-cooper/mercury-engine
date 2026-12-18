/* Client-side prediction of one's own first-person actor. The commands already
 * sent are run again on top of each snapshot's state, with the movement and
 * collision the server uses (p2e_actor_move), so that the view answers the pad
 * at once. Only movement and looking: every rule stays the server's.
 *
 * As p2e/netarena.h: no sockets, no clocks, no allocation, one caller. A
 * P2ePredict is zero-initialized (or reset) before use. */
#ifndef P2E_PREDICT_H
#define P2E_PREDICT_H

#include "p2e/actors.h"
#include "p2e/net.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Commands kept, by tick. More than the command clock can run ahead
 * (P2E_NETGAME_LEAD_MAX); a power of two. A snapshot older than this many
 * commands is shown as it is, without prediction. */
#define P2E_PREDICT_HISTORY 64u
/* A correction up to this is blended away; a larger one is taken at once. */
#define P2E_PREDICT_SNAP_UNITS 1.0f
#define P2E_PREDICT_SNAP_RADIANS 0.5f
/* What is left of a correction after each tick: about 90% is gone in 0.25 s. */
#define P2E_PREDICT_BLEND 0.85f

/* Optional replay policy supplied by the caller. The predicate is checked
 * before each movement step and may be NULL for a step limit alone. */
typedef struct P2ePredictReplayBudget {
    uint32_t steps;
    int (*can_step)(void);
} P2ePredictReplayBudget;

typedef struct P2ePredictStats {
    uint32_t commands;    /* predicted as they were sent */
    uint32_t replayed;    /* run again after snapshots */
    uint32_t reconciled;  /* snapshots compared with a prediction */
    uint32_t corrected;   /* of those, ones that moved it by 1/1000 unit or more */
    uint32_t blended, snapped; /* how those were applied */
    uint32_t overflow;    /* snapshots too old for the history */
    uint32_t budget_fallbacks; /* snapshots shown directly when replay would exceed the budget */
    uint32_t budget_switches; /* transitions between prediction and authority within the same life */
    float error_sum, error_max; /* of the corrections, world units */
    float budget_switch_max; /* largest displayed displacement at such a transition, world units */
} P2ePredictStats;

typedef struct P2ePredict {
    P2eNetInputSample samples[P2E_PREDICT_HISTORY];
    uint32_t ticks[P2E_PREDICT_HISTORY]; /* the tick of each sample */
    uint8_t held[P2E_PREDICT_HISTORY];   /* whether there is one */
    P2ePlayerState state; /* after the command of tick `end` - 1 */
    float position[3];
    uint32_t end;         /* one past the newest tick predicted */
    uint32_t buttons;     /* of the command last run, for new presses */
    float offset[3], yaw_offset, pitch_offset; /* what is left to blend away */
    uint8_t active, serial, known; /* from the server; `known` once reconciled */
    uint8_t suspended; /* keep showing authority until a replay fits the budget */
    const P2ePredictReplayBudget *budget; /* NULL retains the history limit alone */
    P2ePredictStats stats;
} P2ePredict;

/* Forget everything, the statistics too. */
void p2e_predict_reset(P2ePredict *predict);
/* The command of `tick` has been sent: remember it and run it when predicting. */
void p2e_predict_command(P2ePredict *predict, P2eWorld *world, uint32_t slot, uint32_t tick,
                         const P2eNetInputSample *sample);
/* The server's state of the actor after all commands before `next_tick`; run
 * those from `next_tick` to `input_tick` again on top of it. */
void p2e_predict_reconcile(P2ePredict *predict, P2eWorld *world, uint32_t slot, const P2eNetWorldActor *actor,
                           uint32_t next_tick, uint32_t input_tick);
/* Write the predicted actor, with what is left of a correction, into the world.
 * `ticks` 60 Hz ticks of blending have passed. Nothing before a reconcile. */
void p2e_predict_show(P2ePredict *predict, P2eWorld *world, uint32_t slot, unsigned ticks);

#ifdef __cplusplus
}
#endif
#endif
