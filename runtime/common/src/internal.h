/* Shared between the runtime's own sources; not part of the public interface. */
#ifndef P2E_INTERNAL_H
#define P2E_INTERNAL_H

#include "p2e/runtime.h"

static inline const void *p2e_section(const P2eSceneHeader *s, int which)
{
    return (const uint8_t *)s + s->section[which].offset;
}

static inline uint32_t p2e_count(const P2eSceneHeader *s, int which) { return s->section[which].count; }

static inline float p2e_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void p2e_play_sound(P2eWorld *w, uint32_t sound);
void p2e_update_transforms(P2eWorld *w);

/* First-person character (fps.c). */
void p2e_fps_init(P2eWorld *w, const P2eFpsPlayer *p);
void p2e_fps_update(P2eWorld *w, const P2eFpsPlayer *p, float dt, const P2eInput *input);
void p2e_fps_respawn(P2eWorld *w, const P2eFpsPlayer *p);

#endif
