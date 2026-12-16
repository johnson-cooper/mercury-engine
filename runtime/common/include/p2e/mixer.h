/* Which voice plays what, and how loud. Shared by desktop Play and the PS2 so
 * both make the same decisions. Integers only and no heap: the host and the EE,
 * whose floating point differs, cannot disagree. */
#ifndef P2E_MIXER_H
#define P2E_MIXER_H

#include "p2e/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Voice 0 is the music, which effects never take. The rest are effects. */
#define P2E_EFFECT_VOICES 16u
#define P2E_VOICES (1u + P2E_EFFECT_VOICES)

typedef struct P2eMixerVoice {
    uint32_t sound;       /* PAK entry of the effect it last started */
    uint32_t order;       /* counts starts; 0: never started */
    uint32_t ends;        /* the step at which it is free again */
    uint16_t left, right; /* of the request, in P2E_GAIN_ONE units; the bus is not in them */
    uint32_t priority;
} P2eMixerVoice;

/* One per audio device; it lives as long as the device, across scenes. */
typedef struct P2eMixer {
    uint32_t step, starts; /* fixed steps counted, and effects started */
    uint16_t bus[2];       /* P2E_BUS_*, in P2E_GAIN_ONE units */
    P2eMixerVoice voice[P2E_VOICES];
} P2eMixer;

/* Bit n is voice n. */
typedef struct P2eMix {
    uint32_t started; /* effect voices to key on with voice[n].sound */
    uint32_t levels;  /* voices whose gain must be sent; includes `started` */
} P2eMix;

/* Every voice free and both buses full. */
void p2e_mixer_init(P2eMixer *m);
/* Frees every effect voice; the buses stay. For a platform that stops them. */
void p2e_mixer_silence(P2eMixer *m);
/* After a frame's steps: takes the world's volume changes, counted steps and
 * sound requests (all reset), and allocates a voice to each request. */
P2eMix p2e_mixer_update(P2eMixer *m, P2eWorld *w);
/* The gain of a voice with its bus, 0..P2E_GAIN_ONE for each side. */
void p2e_mixer_gain(const P2eMixer *m, uint32_t voice, uint32_t *left, uint32_t *right);
/* `base` scaled by a gain, rounded. `base` is the voice's level at full gain. */
uint32_t p2e_mixer_level(uint32_t base, uint32_t gain);
/* The fixed steps a sound entry keeps a voice busy; 0 if it cannot be played. */
uint32_t p2e_sound_steps(const P2ePak *pak, uint32_t sound_entry);

#ifdef __cplusplus
}
#endif
#endif
