// Test ELF only. Plays the first-person demo to its end by feeding pad input
// through GNU ld --wrap: the controller, collision, triggers, movers and the
// scene restart are the game's own. It steers from the player's position, so
// it does not depend on exact frame timing.
#include "p2e/runtime.h"
#include <math.h>
#include <stdio.h>

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);

enum { WALK, JUMP, WAIT_SENTRY, USE };

typedef struct {
    float x, z;
    int action;
} Waypoint;

// The route through the "Relay Station" template (tools/asset_cooker/firstperson.cpp).
static const Waypoint route[] = {
    {4.1f, -1.9f, WALK},          // power cell on the dock pedestal
    {0, -4.5f, WALK}, {0, -9, WALK}, {0, -13, WALK},
    {-3.2f, -15.75f, WALK},
    {-7.2f, -15.8f, JUMP},        // low crate, high crate, power cell
    {-2, -14, WALK}, {2.2f, -17, WALK},
    {1.2f, -22, WAIT_SENTRY},
    {1.2f, -25, WALK}, {6, -25, WALK}, // up the steps, power cell on the gantry
    {1.2f, -25, WALK},
    {-2.5f, -26.9f, USE},         // console: opens the bay door
    {0, -26.8f, WALK}, {0, -30, WALK},
    {0, -32, WALK},               // the lift restarts the station
};

static const P2eEntity *sentry(const P2eWorld *w)
{
    const P2eMover *movers = (const P2eMover *)((const uint8_t *)w->scene + w->scene->section[P2E_SEC_MOVER].offset);
    for (uint32_t i = 0; i < w->scene->section[P2E_SEC_MOVER].count; ++i)
        if (movers[i].offset[0] > 6.0f) return &w->entities[movers[i].entity];
    return NULL;
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    static unsigned frame, at, waited, respawns, done;
    static float last_z;
    const P2eFpsPlayer *p = (const P2eFpsPlayer *)((const uint8_t *)w->scene + w->scene->section[P2E_SEC_FPS_PLAYER].offset);
    (void)pad;
    if (done || w->next_scene != P2E_NONE || !w->scene->section[P2E_SEC_FPS_PLAYER].count) return;

    const float *pos = w->entities[p->entity].position;
    const Waypoint *to = &route[at];
    const float dx = to->x - pos[0], dz = to->z - pos[2], distance = sqrtf(dx * dx + dz * dz);
    const float feet = pos[1] - p->eye_height;
    float turn = atan2f(-dx, -dz) - w->player.yaw; // yaw 0 looks along -z
    while (turn > 3.14159265f) turn -= 6.2831853f;
    while (turn < -3.14159265f) turn += 6.2831853f;

    P2eInput input = {0};
    int arrived = distance < 0.35f;
    if (!arrived) {
        input.right_x = -turn * 3.0f;
        if (input.right_x > 1) input.right_x = 1;
        if (input.right_x < -1) input.right_x = -1;
        if (fabsf(turn) < 0.25f) input.left_y = -1;
    }
    if (to->action == JUMP && input.left_y < 0 && w->player.grounded && pos[0] < -3.8f && feet < 1.5f && (frame & 1))
        input.buttons = P2E_PAD_CROSS;
    if (to->action == WAIT_SENTRY && arrived) {
        const P2eEntity *guard = sentry(w);
        arrived = !guard || guard->position[0] < -1.2f; // far enough to cross its path
    }
    if (to->action == USE && arrived) {
        if (waited == 5) input.buttons = P2E_PAD_SQUARE;
        arrived = ++waited > 150; // the door takes 1.6 s
    }

    last_z = pos[2];
    ++frame;
    __real_p2e_world_update(w, dt, &input);

    if (pos[2] - last_z > 2.0f) {
        printf("P2E walk respawn=%u waypoint=%u frame=%u\n", ++respawns, at, frame);
        at = 0;
        waited = 0;
        return;
    }
    if (arrived) {
        printf("P2E walk waypoint=%u frame=%u collected=%u x=%d z=%d feet=%d (cm)\n", at, frame,
               (unsigned)w->collected, (int)(pos[0] * 100), (int)(pos[2] * 100), (int)(feet * 100));
        if (at + 1 < sizeof route / sizeof *route) ++at;
    }
    if (w->next_scene != P2E_NONE) {
        printf("P2E walk finished frames=%u collected=%u respawns=%u restarts=%d\n", frame, (unsigned)w->collected,
               respawns, w->next_scene == w->scene_entry);
        done = 1;
    } else if (frame == 5400) { // 90 seconds: something is in the way
        printf("P2E walk stuck waypoint=%u x=%d z=%d feet=%d (cm)\n", at, (int)(pos[0] * 100), (int)(pos[2] * 100),
               (int)(feet * 100));
        done = 1;
    }
}
