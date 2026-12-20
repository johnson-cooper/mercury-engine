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

/* Vehicles (vehicle.c, race.c, driver.c, chase.c), only with P2E_FEATURE_VEHICLES. */
#if P2E_FEATURE_VEHICLES
#define P2E_VEHICLE_CLEARANCE 0.02f /* the sphere rides this far off the ground */
struct P2eVehicles {
    uint32_t count, points, checkpoints; /* 0 points: no track */
    uint8_t gate[P2E_MAX_CHECKPOINTS];   /* the point of each checkpoint */
    float along[P2E_MAX_TRACK_POINTS + 1u]; /* track length from point 0; [points] is a lap */
    float radius[P2E_MAX_TRACK_POINTS];     /* of the turn at each point, 0 where straight */
    float point[P2E_MAX_TRACK_POINTS][3];
    float direction[P2E_MAX_TRACK_POINTS][3]; /* of the gate there, horizontal */
    P2eVehicleState state[P2E_MAX_VEHICLES];
};
size_t p2e_vehicles_memory(const P2eSceneHeader *scene);
void p2e_vehicles_init(P2eWorld *w, uint8_t *arena); /* after the first transforms */
void p2e_vehicles_update(P2eWorld *w, float dt);     /* one step */
void p2e_vehicles_reset(P2eWorld *w, uint32_t entity); /* it or anything below it was activated */
/* Sets the sphere down on the ground below, if there is any within reach; 0 if not. */
int p2e_vehicle_ground(const P2eWorld *w, float center[3], float radius);
void p2e_race_init(P2eWorld *w); /* reads the track */
void p2e_race_enter(const P2eWorld *w, P2eVehicleState *state); /* a vehicle at the start of its race */
/* After the movement of a step: `was` is where each centre was before it. */
void p2e_race_update(P2eWorld *w, float was[][3], const uint8_t *active);
/* Back on the track where it last got on, at rest, facing along it. */
void p2e_race_put_back(P2eWorld *w, P2eVehicleState *state, float radius);
/* How far round the lap a vehicle is, in metres from point 0. */
float p2e_race_distance(const P2eWorld *w, const P2eVehicleState *state);
/* Sets state->point to the nearest point of the track, by where it is. */
void p2e_race_locate(const P2eWorld *w, P2eVehicleState *state);
void p2e_race_follow(P2eWorld *w, P2eVehicleState *state, const float was[3]);
/* The computer driver's controls for the step. */
void p2e_driver_controls(P2eWorld *w, P2eVehicleState *state, const P2eVehicle *record);
/* Moves the chase cameras; dt of a second or more puts them where they belong. */
void p2e_chase_update(P2eWorld *w, float dt);
#endif
/* The quaternion that takes x, y and z to three unit columns at right angles. */
void p2e_quat_from_axes(float q[4], const float x[3], const float y[3], const float z[3]);

/* Particles (particles.c), only with P2E_FEATURE_PARTICLES. */
#if P2E_FEATURE_PARTICLES
typedef struct P2eParticle {
    float position[3], velocity[3];
    uint16_t age, life; /* steps */
} P2eParticle;
typedef struct P2eEmitterState {
    uint32_t random;      /* the generator */
    uint32_t owed;        /* the fraction of a birth, 16.16 */
    uint16_t live, asked; /* living, and asked for by scripts since the last step */
    uint16_t first;       /* of the particle pool; the living are [first, first + live) */
    uint8_t started, on;
    /* Where this emitter's streams are written when it is drawn. */
    uint32_t positions, colors; /* offsets into the stream buffer */
} P2eEmitterState;
struct P2eParticles {
    P2eEmitterState emitter[P2E_MAX_EMITTERS];
    P2eParticle *pool;
    uint8_t *streams;
};
size_t p2e_particles_memory(const P2eSceneHeader *scene);
void p2e_particles_init(P2eWorld *w, uint8_t *arena);
void p2e_particles_update(P2eWorld *w); /* one step, after the final transforms */
/* The emitter of `entity` or of anything below it starts over when enabled. */
void p2e_particles_reset(P2eWorld *w, uint32_t entity);
/* Fills emitter `index`'s streams and `draw`; 0 if it has nothing to show.
 * `view` is used by world emitters, the view's size and camera by canvas ones. */
int p2e_particles_streams(const P2eWorld *w, uint32_t index, const P2eMat4 *view, P2eParticleDraw *draw);
#endif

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
#define P2E_SCRIPT_RESTORED 4u
#define P2E_SCRIPT_RESTORED_HEALTH 8u
void p2e_save_apply(P2eWorld *w);

void p2e_fps_init(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s);
void p2e_fps_update(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s, float dt, const P2eInput *input,
                    uint32_t pressed);
void p2e_fps_respawn(P2eWorld *w, const P2eFpsPlayer *p, P2ePlayerState *s);

/* Runtime UI (ui.c). */
size_t p2e_ui_memory(void);
void p2e_ui_init(P2eWorld *w, uint8_t *arena);
const char *p2e_ui_lookup_text(const P2eWorld *w, uint32_t key);

const char *p2e_data_token_string(const P2eWorld *w, char kind, char key, unsigned *count);

#endif
