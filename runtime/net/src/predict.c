#include "p2e/predict.h"
#include "netgame_internal.h"
#include "p2e/game.h"

#include <math.h>
#include <string.h>

#define PI 3.14159265f
/* A correction below this is none. */
#define NOTHING 0.001f

void p2e_predict_reset(P2ePredict *predict)
{
    if (predict) memset(predict, 0, sizeof *predict);
}

static P2ePlayerState *state_of(P2eWorld *w, uint32_t slot)
{
    if (!slot) return &w->player;
    return w->actors && slot < p2e_actor_count(w) ? &w->actors->others[slot - 1u] : NULL;
}

/* The world's copy of the actor is what p2e_actor_move works on: put the
 * predicted one there, run a command and take it back. */
static void run(P2ePredict *p, P2eWorld *w, uint32_t slot, const P2eNetInputSample *sample)
{
    const uint32_t entity = p2e_actor_entity(w, slot);
    P2ePlayerState *state = state_of(w, slot);
    float *position;
    P2eInput input;
    if (!state || entity >= p2e_entity_count(w) || !p->active) return;
    position = w->entities[entity].position;
    memcpy(position, p->position, sizeof p->position);
    *state = p->state;
    p2e_netgame_input(sample, &input);
    p2e_actor_move(w, slot, &input, input.buttons & ~p->buttons);
    p->buttons = input.buttons;
    p->state = *state;
    memcpy(p->position, position, sizeof p->position);
}

void p2e_predict_command(P2ePredict *p, P2eWorld *w, uint32_t slot, uint32_t tick,
                         const P2eNetInputSample *sample)
{
    const uint32_t index = tick % P2E_PREDICT_HISTORY;
    if (!p || !w || !sample) return;
    p->samples[index] = *sample;
    p->ticks[index] = tick;
    p->held[index] = 1;
    if (p->suspended) return;
    p->end = tick + 1u;
    if (!p->known) return;
    ++p->stats.commands;
    run(p, w, slot, sample);
}

static float wrapped(float angle)
{
    while (angle > PI) angle -= 2.0f * PI;
    while (angle < -PI) angle += 2.0f * PI;
    return angle;
}

/* Run the commands of [from, from + count) on the predicted state. A tick with
 * none gets what the server does with one it has not heard: the last again,
 * and nothing after P2E_NETGAME_REPEAT_TICKS. */
static int replay(P2ePredict *p, P2eWorld *w, uint32_t slot, uint32_t from, uint32_t count)
{
    const P2eNetInputSample neutral = {0};
    P2eNetInputSample last = {0};
    unsigned missing = 0;
    uint32_t i;
    if (p->budget && count > p->budget->steps) return 0;
    last.buttons = (uint16_t)p->buttons;
    for (i = 0; i < count; ++i) {
        const uint32_t tick = from + i, index = tick % P2E_PREDICT_HISTORY;
        if (p->budget && p->budget->can_step && !p->budget->can_step()) return 0;
        if (p->held[index] && p->ticks[index] == tick) {
            last = p->samples[index];
            missing = 0;
        } else if (++missing > P2E_NETGAME_REPEAT_TICKS) {
            last = neutral;
        }
        ++p->stats.replayed;
        run(p, w, slot, &last);
    }
    return 1;
}

void p2e_predict_reconcile(P2ePredict *p, P2eWorld *w, uint32_t slot, const P2eNetWorldActor *actor,
                           uint32_t next_tick, uint32_t input_tick)
{
    const P2ePlayerState *current;
    P2ePlayerState authoritative;
    float before[3], yaw, pitch;
    uint32_t count = input_tick - next_tick, k;
    int comparable, active, same_life, was_suspended;
    if (!p || !w || !actor || !(current = state_of(w, slot))) return;
    active = (actor->flags & P2E_NET_ACTOR_ACTIVE) != 0;
    /* A prediction of this very life, so that the two can be compared. */
    same_life = p->known && p->active && active && p->serial == actor->serial;
    was_suspended = p->suspended;
    comparable = same_life && !was_suspended;
    memcpy(before, p->position, sizeof before);
    yaw = p->state.yaw;
    pitch = p->state.pitch;

    p->state = *current; /* what the snapshot does not carry: the spawn point */
    memcpy(p->position, actor->position, sizeof p->position);
    p->state.yaw = (float)actor->yaw / 32767.0f * PI;
    p->state.pitch = (float)actor->pitch / 32767.0f * PI;
    p->state.rise = actor->rise;
    p->state.grounded = (actor->flags & P2E_NET_ACTOR_GROUNDED) != 0;
    p->buttons = actor->buttons;
    p->active = (uint8_t)active;
    p->serial = actor->serial;
    p->known = 1;
    p->suspended = 0;
    /* The server may already be past the newest command. */
    if (count >= UINT32_C(0x80000000)) count = 0;
    if (count > P2E_PREDICT_HISTORY) {
        ++p->stats.overflow;
        p->suspended = active && p->budget != NULL;
        comparable = 0;
        count = 0;
    }
    /* Nothing has been sent yet: nothing to run. */
    if (!p->stats.commands && !p->held[(next_tick + count - 1u) % P2E_PREDICT_HISTORY]) count = 0;
    if (active && count) {
        authoritative = p->state;
        if (!replay(p, w, slot, next_tick, count)) {
            /* The display takes the new authority this frame. Keep the input
             * history for a future snapshot, with no partial replay to finish. */
            p->state = authoritative;
            memcpy(p->position, actor->position, sizeof p->position);
            p->buttons = actor->buttons;
            p->suspended = 1;
            ++p->stats.budget_fallbacks;
            comparable = 0;
            count = 0;
        }
    }
    /* Where the clock jumped, the old and new predictions are of other ticks. */
    if (p->end != next_tick + count) comparable = 0;
    p->end = next_tick + count;

    if (same_life && was_suspended != p->suspended) {
        float distance_sq = 0.0f;
        for (k = 0; k < 3; ++k) {
            const float moved = before[k] + p->offset[k] - p->position[k];
            distance_sq += moved * moved;
        }
        const float distance = sqrtf(distance_sq);
        ++p->stats.budget_switches;
        if (distance > p->stats.budget_switch_max) p->stats.budget_switch_max = distance;
    }

    if (!comparable) {
        memset(p->offset, 0, sizeof p->offset);
        p->yaw_offset = p->pitch_offset = 0.0f;
        return;
    }
    {
        float moved[3], error, turned = wrapped(yaw - p->state.yaw), tipped = pitch - p->state.pitch;
        for (k = 0; k < 3; ++k) moved[k] = before[k] - p->position[k];
        error = sqrtf(moved[0] * moved[0] + moved[1] * moved[1] + moved[2] * moved[2]);
        ++p->stats.reconciled;
        if (error < NOTHING && fabsf(turned) < NOTHING && fabsf(tipped) < NOTHING) return;
        ++p->stats.corrected;
        p->stats.error_sum += error;
        if (error > p->stats.error_max) p->stats.error_max = error;
        /* Keep showing what was shown, and let it close on the new one. */
        for (k = 0; k < 3; ++k) p->offset[k] += moved[k];
        p->yaw_offset = wrapped(p->yaw_offset + turned);
        p->pitch_offset += tipped;
        if (p->offset[0] * p->offset[0] + p->offset[1] * p->offset[1] + p->offset[2] * p->offset[2] >
                P2E_PREDICT_SNAP_UNITS * P2E_PREDICT_SNAP_UNITS ||
            fabsf(p->yaw_offset) > P2E_PREDICT_SNAP_RADIANS || fabsf(p->pitch_offset) > P2E_PREDICT_SNAP_RADIANS) {
            memset(p->offset, 0, sizeof p->offset);
            p->yaw_offset = p->pitch_offset = 0.0f;
            ++p->stats.snapped;
        } else {
            ++p->stats.blended;
        }
    }
}

void p2e_predict_show(P2ePredict *p, P2eWorld *w, uint32_t slot, unsigned ticks)
{
    const uint32_t entity = w ? p2e_actor_entity(w, slot) : P2E_NONE;
    P2ePlayerState *state;
    unsigned i, k;
    if (!p || !p->known || !(state = state_of(w, slot)) || entity >= p2e_entity_count(w)) return;
    for (i = 0; i < ticks; ++i) {
        for (k = 0; k < 3; ++k) p->offset[k] *= P2E_PREDICT_BLEND;
        p->yaw_offset *= P2E_PREDICT_BLEND;
        p->pitch_offset *= P2E_PREDICT_BLEND;
    }
    *state = p->state;
    state->yaw = wrapped(p->state.yaw + p->yaw_offset);
    state->pitch = p->state.pitch + p->pitch_offset;
    for (k = 0; k < 3; ++k) w->entities[entity].position[k] = p->position[k] + p->offset[k];
    p2e_look_rotation(w->entities[entity].rotation, state->yaw, state->pitch);
}
