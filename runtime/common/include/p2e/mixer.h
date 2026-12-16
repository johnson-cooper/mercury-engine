/* Which voice plays what, how loud and how fast. Shared by desktop Play and the
 * PS2 so both make the same decisions. No heap. Allocation and fades are in
 * integers; the host and the EE, whose floating point differs, can only differ
 * in the rounding of a level that comes from a position. */
#ifndef P2E_MIXER_H
#define P2E_MIXER_H

#include "p2e/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A pitch outside this range is clamped to it. */
#define P2E_PITCH_MIN (P2E_GAIN_ONE / 2u)
#define P2E_PITCH_MAX (P2E_GAIN_ONE * 2u)

/* Voice 0 is the music, which effects never take. The rest are effects. */
#define P2E_EFFECT_VOICES 16u
#define P2E_VOICES (1u + P2E_EFFECT_VOICES)

typedef struct P2eMixerVoice {
    uint32_t sound;       /* PAK entry of the effect it last started */
    uint32_t order;       /* counts starts; 0: never started */
    uint32_t ends;        /* the step at which it is free again */
    uint16_t left, right; /* of the request, in P2E_GAIN_ONE units; the bus is not in them */
    uint32_t priority;
    uint32_t loop;        /* handle of the loop it is playing, or 0 */
    uint16_t pitch;       /* of the sound's rate, in P2E_GAIN_ONE units */
} P2eMixerVoice;

/* One per audio device; it lives as long as the device, across scenes. */
typedef struct P2eMixer {
    uint32_t step, starts; /* fixed steps counted, and effects started */
    uint16_t bus[2];       /* P2E_BUS_*, in P2E_GAIN_ONE units */
    /* The scene's music and its fade, which multiplies the music bus. */
    uint32_t music;              /* PAK entry, or P2E_NONE */
    uint32_t fade_at, fade_total; /* the fade-in, in steps */
    uint16_t fade;               /* in P2E_GAIN_ONE units */
    uint16_t fade_from;          /* `fade` when the fade-out began */
    uint8_t fading_out;
    P2eMixerVoice voice[P2E_VOICES];
} P2eMixer;

/* Bit n is voice n. A platform applies `stopped` first. */
typedef struct P2eMix {
    uint32_t started; /* effect voices to key on with voice[n].sound; repeating if voice[n].loop */
    uint32_t levels;  /* voices whose gain must be sent; includes `started` */
    uint32_t stopped; /* effect voices to key off; never one of `started` */
    uint32_t pitch;   /* effect voices whose voice[n].pitch changed, without restarting */
} P2eMix;

/* Every voice free, both buses full and no music. */
void p2e_mixer_init(P2eMixer *m);
/* Frees every effect voice and forgets the music; the buses stay. For a
 * platform that stops them all. */
void p2e_mixer_silence(P2eMixer *m);
/* When a world has been loaded: stops every loop of the one before and starts
 * the music's fade-in if the scene's music differs. */
P2eMix p2e_mixer_scene(P2eMixer *m, const P2eWorld *w);
/* After a frame's steps: takes the world's volume changes, counted steps and
 * sound requests (all reset), allocates a voice to each request and then to
 * each waiting loop, and follows the loops and the music's fade. */
P2eMix p2e_mixer_update(P2eMixer *m, P2eWorld *w);
/* The gain of a voice with its bus, and for the music its fade,
 * 0..P2E_GAIN_ONE for each side. */
void p2e_mixer_gain(const P2eMixer *m, uint32_t voice, uint32_t *left, uint32_t *right);
/* `base` scaled by a gain, rounded. `base` is the voice's level at full gain. */
uint32_t p2e_mixer_level(uint32_t base, uint32_t gain);
/* The fixed steps a sound entry keeps a voice busy; 0 if it cannot be played. */
uint32_t p2e_sound_steps(const P2ePak *pak, uint32_t sound_entry);
/* The steps of a scene's fade of `seconds`; 0 for no fade. */
uint32_t p2e_fade_steps(float seconds);

#ifdef __cplusplus
}
#endif
#endif
