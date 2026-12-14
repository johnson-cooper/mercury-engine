// Test ELF only. GNU ld --wrap supplies fixed-step input without touching
// PCSX2's shared controller devices or changing the game, PAK or runtime.
#include "p2e/runtime.h"
#include <stdio.h>

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);

void __wrap_p2e_world_update(P2eWorld *world, float dt, const P2eInput *pad)
{
    static const unsigned first[] = {63, 170, 205, 300, 399, 436, 494};
    static const unsigned second[] = {36, 126, 172, 224, 273, 330, 381, 435, 510};
    static unsigned step;
    (void)pad;
    if (world->next_scene != P2E_NONE) return;
    if (world->time == 0) step = 0;
    int start = world->scene_entry == world->pak->header->startup_scene;
    const unsigned *jumps = start ? first : second;
    unsigned count = (start ? sizeof first : sizeof second) / sizeof *jumps;
    P2eInput input = { .buttons = P2E_PAD_RIGHT };
    for (unsigned i = 0; i < count; ++i)
        if (step >= jumps[i] && step < jumps[i] + 25) input.buttons |= P2E_PAD_CROSS;
    ++step;
    __real_p2e_world_update(world, dt, &input);
    if (step % 30 == 0 && world->scene->camera_follow >= 0) {
        const float *pos = world->entities[world->scene->camera_follow].position;
        printf("P2E replay step=%u x=%d y=%d\n", step, (int)pos[0], (int)pos[1]);
    }
    if (world->next_scene != P2E_NONE)
        printf("P2E replay from=%u to=%u steps=%u collected=%u\n",
               (unsigned)world->scene_entry, (unsigned)world->next_scene, step, (unsigned)world->collected);
}
