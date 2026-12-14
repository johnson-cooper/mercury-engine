// Test ELF only. Walks through the streaming fixture's scenes by setting
// next_scene, as a goal trigger would, through GNU ld --wrap. It plays effects
// and requests saves while the music streams. The loading, textures and audio
// are the game's own. streaming.mjs lists what each step must cause.
#include "p2e/runtime.h"
#include "p2e/save.h"
#include <stdio.h>

void __real_p2e_world_update(P2eWorld *, float, const P2eInput *);
void __wrap_p2e_world_update(P2eWorld *, float, const P2eInput *);

// A scene is told apart by the red of its clear colour.
typedef struct {
    uint8_t scene;
    unsigned updates, save_at; // save_at 0: no save during this step
} Step;

static const Step script[] = {
    {1, 240, 120}, // A: big streamed music
    {2, 240, 0},   // B: same music, another group
    {1, 120, 0},   // and back
    {2, 120, 0},
    {3, 960, 300}, // C: other streamed music, long enough to loop
    {3, 120, 0},   // restart: nothing to read
    {4, 180, 0},   // D: music in SPU2 memory
    {3, 180, 0},   // and a stream again
    {5, 180, 60},  // E: silence
    {1, 300, 120}, // A: from silence
};
enum { STEPS = sizeof script / sizeof *script };

static uint32_t entry_of(const P2ePak *pak, uint8_t red)
{
    for (uint32_t i = 0; i < pak->header->asset_count; ++i) {
        if (pak->entries[i].type != P2E_ASSET_SCENE) continue;
        const P2eSceneHeader *s = p2e_pak_blob(pak, i);
        if (s->clear_color[0] == red) return i;
    }
    return P2E_NONE;
}

static uint32_t effect_of(const P2ePak *pak)
{
    for (uint32_t i = 0; i < pak->header->asset_count; ++i) {
        if (pak->entries[i].type != P2E_ASSET_SOUND) continue;
        const P2eSoundHeader *s = p2e_pak_blob(pak, i);
        if (!s->stream_offset && !s->loop) return i;
    }
    return P2E_NONE;
}

void __wrap_p2e_world_update(P2eWorld *w, float dt, const P2eInput *pad)
{
    static unsigned step, updates;
    static uint32_t effect = P2E_NONE;
    __real_p2e_world_update(w, dt, pad);
    if (step == STEPS || w->next_scene != P2E_NONE) return;
    if (effect == P2E_NONE) effect = effect_of(w->pak);
    ++updates;
    if (effect != P2E_NONE && updates % 20 == 0 && w->sound_count < P2E_MAX_SOUND_EVENTS)
        w->sounds[w->sound_count++] = effect;
    if (updates == script[step].save_at && w->game) w->game->request = P2E_REQUEST_SAVE;
    if (updates < script[step].updates) return;
    updates = 0;
    if (++step == STEPS) {
        printf("P2E stream done\n");
        return;
    }
    w->next_scene = entry_of(w->pak, script[step].scene);
    printf("P2E stream step=%u scene=%u\n", step, (unsigned)w->next_scene);
}
