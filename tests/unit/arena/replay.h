/* Shared referee for the host and PS2. It observes the public match state,
 * steers with pad axes, and supplies the same policy to both runtimes. */
#ifndef ARENA_REPLAY_H
#define ARENA_REPLAY_H
#include "p2e/game.h"
#include <math.h>
#include <stdio.h>

#define ARENA_STEPS 4200u

typedef struct ArenaReplay {
    int around_cover, approached_cover, north_side_seen, stress_frames, max_projectiles;
    uint32_t input_hash;
} ArenaReplay;

static inline float arena_axis(float delta, float scale)
{
    const float clamped = fmaxf(-1.0f, fminf(1.0f, delta / scale));
    const int axis = (int)(clamped * 127.0f + (clamped >= 0.0f ? 0.5f : -0.5f));
    return (float)axis / 127.0f;
}

static inline uint32_t arena_bot(P2eWorld *w, uint32_t after)
{
    return p2e_find(w, p2e_hash("arena-bot"), after);
}

static inline P2eInput arena_input(P2eWorld *w)
{
    P2eInput input = {0, 0, 0, 0, 0};
    float eye[3], dir[3], dx = 0, dy = 0, dz = 0;
    float closest = 100000.0f;
    uint32_t e = P2E_NONE;
    int i;
    const int bolt = p2e_var(w, 8) && !p2e_var(w, 9) && p2e_var(w, 5);
    /* Let the bots earn the first death, then fight for the score limit. */
    if ((p2e_var(w, 8) && !p2e_var(w, 11)) || p2e_var(w, 7) || !p2e_aim(w, eye, dir)) return input;
    if (p2e_var(w, 6) != bolt) input.buttons |= P2E_PAD_L1;
    for (i = 0; i < 3; i++) {
        float x, y, z, d2;
        P2eShot shot;
        const float *to;
        e = arena_bot(w, e);
        if (e == P2E_NONE) break;
        if (!p2e_health(w, e)) continue;
        to = p2e_position(w, e);
        x = to[0] - eye[0]; y = to[1] - eye[1]; z = to[2] - eye[2];
        d2 = x*x + y*y + z*z;
        {
            const float aim[] = {x, y, z};
            if (d2 >= closest || p2e_hitscan(w, eye, aim, sqrtf(d2), p2e_player(w), &shot) != P2E_QUERY_HIT || shot.target != e)
                continue;
        }
        closest = d2;
        dx = x; dy = y; dz = z;
    }
    if (closest < 100000.0f) {
        const float cross = dir[0] * dz - dir[2] * dx;
        const float dot = dir[0] * dx + dir[2] * dz;
        const float yaw = atan2f(cross, dot);
        const float pitch = atan2f(dy, sqrtf(dx*dx + dz*dz)) - asinf(dir[1]);
        input.right_x = arena_axis(yaw, 2.4f / 60.0f);
        input.right_y = -arena_axis(pitch, 2.4f * 0.7f / 60.0f);
        if (fabsf(yaw) < 0.06f && fabsf(pitch) < 0.045f) input.buttons |= P2E_PAD_R1;
    }
    return input;
}

static inline void arena_record(ArenaReplay *run, const P2eInput *input)
{
    /* Hash the digital buttons and the two quantized pad axes, step by step. */
    run->input_hash = (run->input_hash ^ input->buttons) * 16777619u;
    run->input_hash = (run->input_hash ^ (uint32_t)(int32_t)roundf(input->right_x * 127.0f)) * 16777619u;
    run->input_hash = (run->input_hash ^ (uint32_t)(int32_t)roundf(input->right_y * 127.0f)) * 16777619u;
}

static inline void arena_watch(P2eWorld *w, ArenaReplay *run)
{
    int active = 0, i;
    uint32_t e = P2E_NONE;
    for (i = 0; i < 3; i++) {
        const int mask = 1 << i;
        e = arena_bot(w, e);
        if (!p2e_enabled(w, e) || !p2e_health(w, e)) {
            run->north_side_seen &= ~mask;
            run->approached_cover &= ~mask;
            continue;
        }
        ++active;
        if (!run->around_cover && p2e_path_status(w, e) == P2E_PATH_READY) {
            const float *bot = p2e_position(w, e);
            const uint32_t player_id = p2e_player(w);
            const float *player = p2e_position(w, player_id);
            if (bot[2] < -0.55f) run->north_side_seen |= mask;
            if ((run->north_side_seen & mask) && fabsf(bot[0]) > 2.75f && fabsf(bot[2]) < 0.5f)
                run->approached_cover |= mask;
            if ((run->approached_cover & mask) && bot[2] > 0.55f && player[2] > 0.55f && p2e_health(w, player_id)) {
                const float dx = player[0] - bot[0], dz = player[2] - bot[2];
                const P2eQueryFilter filter = {P2E_QUERY_ALL, -1};
                P2eQueryHit hit;
                if (dx*dx + dz*dz < 25.0f && p2e_query_segment(w, bot, player, filter, &hit) == P2E_QUERY_MISS)
                    run->around_cover = 1;
            }
        }
    }
    if (active == 3 && p2e_var(w, 12)) ++run->stress_frames;
    if (p2e_var(w, 12) > run->max_projectiles) run->max_projectiles = p2e_var(w, 12);
}

static inline int arena_pass(P2eWorld *w, const ArenaReplay *run)
{
    return p2e_var(w, 7) == 1 && p2e_var(w, 0) == 5 && p2e_var(w, 8) > 0 && p2e_var(w, 9) > 0 && p2e_var(w, 10) > 0 &&
        p2e_var(w, 11) > 0 && run->around_cover && run->stress_frames && !w->dropped_events;
}

static inline void arena_report(P2eWorld *w, const ArenaReplay *run, char *out, size_t n)
{
    snprintf(out, n, "score=%d:%d:%d:%d winner=%d arc=%d pulse=%d deaths=%d respawns=%d around=%d dropped=%u input=%08x",
        (int)p2e_var(w, 0), (int)p2e_var(w, 1), (int)p2e_var(w, 2), (int)p2e_var(w, 3), (int)p2e_var(w, 7),
        (int)p2e_var(w, 8), (int)p2e_var(w, 9), (int)p2e_var(w, 10), (int)p2e_var(w, 11),
        run->around_cover, (unsigned)w->dropped_events, (unsigned)run->input_hash);
}
#endif

