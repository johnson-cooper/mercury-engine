/* Shared between the runtime's own sources; not part of the public interface. */
#ifndef P2E_INTERNAL_H
#define P2E_INTERNAL_H

#include "p2e/game.h"
#include "p2e/save.h"
#include "p2e/skin.h"

#define P2E_ROUND_UP(n) (((size_t)(n) + (size_t)(P2E_ALIGN - 1u)) & ~(size_t)(P2E_ALIGN - 1u))
/* Top bit of a `clips` byte: the entity has a script. */
#define P2E_SCRIPTED 0x80u

static inline const void *p2e_section(const P2eSceneHeader *s, int which)
{
    return (const uint8_t *)s + s->section[which].offset;
}

static inline uint32_t p2e_count(const P2eSceneHeader *s, int which) { return s->section[which].count; }

static inline float p2e_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static inline const P2ePlayer *player_of(const P2eWorld *w)
{
    return p2e_count(w->scene, P2E_SEC_PLAYER) ? (const P2ePlayer *)p2e_section(w->scene, P2E_SEC_PLAYER) : NULL;
}

void p2e_update_transforms(P2eWorld *w);
/* The entity and every ancestor are enabled, whatever sectors hold them. */
static inline int p2e_flags_enabled(const P2eWorld *w, uint32_t entity)
{
    int32_t at;
    for (at = (int32_t)entity; at >= 0; at = w->entities[at].parent)
        if (!(w->entities[at].flags & P2E_ENTITY_ENABLED)) return 0;
    return 1;
}

/* World sectors (sector.c), only with P2E_FEATURE_SECTORS. */
#if P2E_FEATURE_SECTORS
struct P2eSectors {
    uint32_t count, slots;
    uint8_t *of; /* per entity: 1 + the sector it belongs to, or 0 */
    uint8_t state[P2E_MAX_SECTORS];     /* P2eSectorState */
    uint8_t near[P2E_MAX_SECTORS];      /* the camera keeps it wanted */
    uint8_t pinned[P2E_MAX_SECTORS];    /* a script does */
    uint8_t in_slot[P2E_MAX_SECTOR_SLOTS]; /* 1 + the sector, or 0 */
    uint32_t ticket[P2E_MAX_SECTOR_SLOTS];
    uint8_t show_all;
};
size_t p2e_sectors_memory(const P2eSceneHeader *scene);
void p2e_sectors_init(P2eWorld *w, uint8_t *arena);
void p2e_sectors_start(P2eWorld *w);  /* the start view's, before the first step */
void p2e_sectors_update(P2eWorld *w); /* once a step, after the camera */
/* The culling spheres of a sector's instances, now that its meshes are here. */
void p2e_sector_bounds(P2eWorld *w, uint32_t sector); /* world.c */
#endif

/* The entity belongs to a sector that is not loaded. */
static inline int p2e_unloaded(const P2eWorld *w, uint32_t entity)
{
#if P2E_FEATURE_SECTORS
    const struct P2eSectors *q = w->sectors;
    return q && q->of[entity] && q->state[q->of[entity] - 1u] != P2E_SECTOR_LOADED;
#else
    (void)w, (void)entity;
    return 0;
#endif
}
/* The camera the meshes are drawn through, or NULL (render.c). */
const P2eCamera *p2e_active_camera(const P2eWorld *w);
/* Rotates a quaternion about one of its local axes. */
void p2e_rotate_quat(float q[4], int axis, float radians);
void p2e_quat_mul(float out[4], const float a[4], const float b[4]); /* out = a*b; out may alias */

/* Gameplay (gameplay.c). */
size_t p2e_gameplay_memory(const P2eSceneHeader *scene);
void p2e_gameplay_init(P2eWorld *w, uint8_t *arena);
void p2e_animate(P2eWorld *w, float dt);
void p2e_scripts_start(P2eWorld *w);
void p2e_scripts_contact(P2eWorld *w, uint32_t entity, int inside);
void p2e_scripts_update(P2eWorld *w, float dt); /* timers, update, events */
void p2e_nav_update(P2eWorld *w);               /* a bounded part of one path search */

/* Skeletal animation (skin.c), only with P2E_FEATURE_SKINNING. */
void p2e_skins_advance(P2eWorld *w, float dt);
void p2e_skins_reset(P2eWorld *w, uint32_t entity);

/* An attached entity's joint pose, kept until its skin's state changes. */
typedef struct P2eSocketState {
    P2eSkinState seen; /* the state `pose` was computed from */
    float pose[12];    /* p2e_skin_joint of it */
    uint32_t record;   /* of the skin section: the parent's */
    uint32_t bind;     /* `pose` is of the bind pose */
} P2eSocketState;

/* 2D player (player2d.c). */
void p2e_player2d_update(P2eWorld *w, const P2ePlayer *p, P2ePlayerState *s, float dt, const P2eInput *input, uint32_t pressed);
void p2e_player2d_respawn(P2eWorld *w, const P2ePlayer *p, P2ePlayerState *s);

/* First-person character (fps.c). */
/* `p` names the entity and the movement settings, `s` the actor's own state. */
void p2e_fps_init(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s);
void p2e_fps_update(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s, float dt, const P2eInput *input,
                    uint32_t pressed);
void p2e_fps_respawn(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s);

const char *p2e_data_token_string(const P2eWorld *w, char kind, char key, unsigned *count);

#endif
