/* Native gameplay API. A project's scripts include this header and register
 * their behaviours with P2E_REGISTER; the same sources are linked into the PS2
 * ELF and into the library the editor preview loads. C99, no heap.
 *
 * A behaviour is attached to an entity by name. In each step the runtime calls
 * start (once, when its entity is first enabled), contact (the player entered or
 * left the entity's trigger), update, then event. Scripts of disabled entities
 * are not called, except destroy when p2e_despawn disables them. Entities are
 * fixed per scene: spawning enables a disabled one. */
#ifndef P2E_GAME_H
#define P2E_GAME_H

#include "p2e/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_SCRIPT_STATE_BYTES 64u

/* One behaviour on one entity. `state` is zero at scene start and after a spawn. */
typedef struct P2eScript {
    uint32_t entity;
    uint32_t behaviour; /* index in the registered table, or P2E_NONE if unknown */
    uint32_t ref;       /* entity, scene entry or sound entry chosen in the editor, or P2E_NONE */
    uint32_t flags;     /* used by the runtime */
    float param[4];     /* set in the editor */
    union {
        int32_t i[P2E_SCRIPT_STATE_BYTES / 4];
        float f[P2E_SCRIPT_STATE_BYTES / 4];
        uint8_t bytes[P2E_SCRIPT_STATE_BYTES];
    } state;
} P2eScript;

/* Any callback may be NULL. */
typedef struct P2eBehaviour {
    const char *name;
    void (*start)(P2eWorld *w, P2eScript *self);
    void (*update)(P2eWorld *w, P2eScript *self, float dt);
    void (*contact)(P2eWorld *w, P2eScript *self, int entered);
    void (*event)(P2eWorld *w, P2eScript *self, const P2eEvent *e);
    void (*destroy)(P2eWorld *w, P2eScript *self);
} P2eBehaviour;

#if defined(P2E_SCRIPT_LIBRARY) && defined(_WIN32)
#define P2E_EXPORT __declspec(dllexport)
#elif defined(P2E_SCRIPT_LIBRARY)
#define P2E_EXPORT __attribute__((visibility("default")))
#else
#define P2E_EXPORT
#endif

/* In exactly one script file, once: P2E_REGISTER({"door", door_start}, ...); */
#define P2E_REGISTER(...)                                               \
    P2E_EXPORT const P2eBehaviour p2e_behaviours[] = {__VA_ARGS__};     \
    P2E_EXPORT const uint32_t p2e_behaviour_count = (uint32_t)(sizeof p2e_behaviours / sizeof p2e_behaviours[0])
extern P2E_EXPORT const P2eBehaviour p2e_behaviours[];
extern P2E_EXPORT const uint32_t p2e_behaviour_count;

/* Platform: call after p2e_world_init. Returns how many scripts name a
 * behaviour that is not in the table; those do nothing. */
uint32_t p2e_world_bind(P2eWorld *w, const P2eBehaviour *behaviours, uint32_t count, P2eGame *game);

/* --- Input ----------------------------------------------------------------- */
const P2eInput *p2e_input(const P2eWorld *w);
uint32_t p2e_pressed(const P2eWorld *w); /* buttons that went down this step */

/* --- Menu focus ------------------------------------------------------------ */
#define P2E_MENU_ITEMS 32u
#define P2E_EVENT_ACTIVATE p2e_hash("p2e.activate")
/* Call once per step. D-pad edges move between the first 32 enabled tagged
 * entities in canvas x/y. CROSS queues a zero-valued activation and returns
 * its target unless focus moved. All other calls return P2E_NONE. */
uint32_t p2e_menu_update(P2eWorld *w, uint32_t tag, const uint8_t highlight[4]);
uint32_t p2e_focused(const P2eWorld *w);

/* --- Entities. Calls with an out-of-range entity do nothing. --------------- */
uint32_t p2e_entity_count(const P2eWorld *w);
/* Local position (x,y,z); 2D entities use canvas pixels, +y down. NULL if out of range. */
float *p2e_position(P2eWorld *w, uint32_t entity);
void p2e_world_position(const P2eWorld *w, uint32_t entity, float out[3]); /* as of the last transform update */
void p2e_rotate(P2eWorld *w, uint32_t entity, int axis, float radians);
int p2e_enabled(const P2eWorld *w, uint32_t entity);
int p2e_has_tag(const P2eWorld *w, uint32_t entity, uint32_t tag);
/* The next entity with `tag` after `after` (P2E_NONE starts over), or P2E_NONE. */
uint32_t p2e_find(const P2eWorld *w, uint32_t tag, uint32_t after);
/* Enables an entity in its authored pose, with fresh script state, timers and animation. */
void p2e_activate(P2eWorld *w, uint32_t entity);
/* Activates the first disabled entity with `tag`: a pool. P2E_NONE if all are in use. */
uint32_t p2e_spawn(P2eWorld *w, uint32_t tag);
void p2e_despawn(P2eWorld *w, uint32_t entity);

/* --- Collision, between entities that have triggers ------------------------ */
int p2e_overlap(const P2eWorld *w, uint32_t a, uint32_t b);
/* The first enabled entity with `tag` overlapping `entity`, or P2E_NONE. */
uint32_t p2e_touching(const P2eWorld *w, uint32_t entity, uint32_t tag);

/* --- Player ---------------------------------------------------------------- */
uint32_t p2e_player(const P2eWorld *w); /* entity, or P2E_NONE */
void p2e_hurt_player(P2eWorld *w);      /* sends it back to the start or checkpoint */
void p2e_checkpoint(P2eWorld *w);       /* respawn here from now on, until the scene restarts */

/* --- Events and timers ----------------------------------------------------- */
void p2e_send(P2eWorld *w, uint32_t target, uint32_t name, int32_t value);
/* Sends `name` to `entity` after `seconds`, then every `seconds` if `repeat`.
 * Replaces a timer with the same entity and name. */
void p2e_timer(P2eWorld *w, uint32_t entity, uint32_t name, float seconds, int repeat);
void p2e_cancel_timer(P2eWorld *w, uint32_t entity, uint32_t name);

/* --- Game state, saves, scenes --------------------------------------------- */
int32_t p2e_var(const P2eWorld *w, uint32_t index);
void p2e_set_var(P2eWorld *w, uint32_t index, int32_t value);
/* Asks the platform to save or load a slot after this step; see p2e/save.h.
 * The result arrives as an event to every script, `value` being a P2E_SAVE_*:
 * after a save, P2E_EVENT_SAVED; after a load that failed, P2E_EVENT_NOT_LOADED
 * (one that worked leaves the scene). Saves less than a second apart are
 * ignored, with no event: memory cards wear and stall. */
#define P2E_EVENT_SAVED p2e_hash("p2e.saved")
#define P2E_EVENT_NOT_LOADED p2e_hash("p2e.not_loaded")
void p2e_request_save(P2eWorld *w, uint32_t slot);
void p2e_request_load(P2eWorld *w, uint32_t slot);
uint32_t p2e_save_status(const P2eWorld *w);
/* Fades out and switches to a scene entry; P2E_NONE restarts the current one. */
void p2e_load_scene(P2eWorld *w, uint32_t scene_entry);

/* --- Presentation ---------------------------------------------------------- */
void p2e_play_sound(P2eWorld *w, uint32_t sound_entry);
/* Keyframe animation of an entity: play from the start, or stop where it is. */
void p2e_play(P2eWorld *w, uint32_t entity);
void p2e_stop(P2eWorld *w, uint32_t entity);
int p2e_playing(const P2eWorld *w, uint32_t entity);
/* Forces a sprite sheet clip (P2E_CLIP_*) on an animated sprite; P2E_NONE releases it. */
void p2e_set_clip(P2eWorld *w, uint32_t entity, uint32_t clip);

#ifdef __cplusplus
}
#endif
#endif
