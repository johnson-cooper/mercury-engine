#ifndef PS2_AUDIO_H
#define PS2_AUDIO_H

#include "p2e/runtime.h"

// Sound entries in the PAK are SPU2 ADPCM (P2eSoundHeader). The main loop owns
// the calls; the backend owns the SPU2 and whatever IOP modules it needs.

// Once, after the PAK is validated. A non-null return is a terminal error.
const char *audio_init(const P2ePak *pak);
// After a world is loaded: start the scene's music, or keep it if unchanged.
void audio_scene(const P2eWorld *world);
// After the update steps of a frame: start world->sounds and set sound_count to 0.
void audio_update(P2eWorld *world);
// Optional asynchronous query. Unavailable without an active audio service.
void audio_sample_iop(void);
int audio_iop_free(unsigned *bytes);

#endif
