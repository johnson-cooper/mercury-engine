// Silent placeholder until the SPU2 backend lands.
#include "audio.h"

const char *audio_init(const P2ePak *pak)
{
    (void)pak;
    return NULL;
}

void audio_scene(const P2eWorld *world)
{
    (void)world;
}

void audio_update(P2eWorld *world)
{
    world->sound_count = 0;
}
