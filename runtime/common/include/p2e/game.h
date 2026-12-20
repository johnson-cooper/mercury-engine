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

#include "p2e/query.h"
#include "p2e/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_SCRIPT_STATE_BYTES 64u

/* A network party game (contract C24): the server keeps these two variables,
 * and rules tell it apart from single player by the first. */
#define P2E_PARTY_VAR 31u      /* 0: no party; else 4, plus a bit for each player seated */
#define P2E_PARTY_LEAD_VAR 30u /* the player who holds the menu, the talk or the turn */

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
    /* Nonzero marks a view behaviour; 0, the default, a rules behaviour. Rules
     * run where the game is simulated. Views run there too in single player,
     * and on a client after it has a snapshot. A view only reads the world and
     * changes what is shown or heard: 2D entities, sounds and the camera. It
     * takes what it needs to know from variables: a client has no health, no
     * timers of the rules and no events from them. */
    uint32_t view;
} P2eBehaviour;

#if defined(P2E_SCRIPT_LIBRARY) && defined(_WIN32)
#define P2E_EXPORT __declspec(dllexport)
#elif defined(P2E_SCRIPT_LIBRARY)
#define P2E_EXPORT __attribute__((visibility("default")))
#else
#define P2E_EXPORT
#endif

/* A table written by position before a field was added leaves it zero, which is
 * what it means, so GCC and Clang are told not to warn inside the table. */
#if defined(__GNUC__) && !defined(__TINYC__)
#define P2E_TABLE_BEGIN _Pragma("GCC diagnostic push") \
    _Pragma("GCC diagnostic ignored \"-Wmissing-field-initializers\"")
#define P2E_TABLE_END _Pragma("GCC diagnostic pop")
#else
#define P2E_TABLE_BEGIN
#define P2E_TABLE_END
#endif

/* In exactly one script file, once: P2E_REGISTER({"door", door_start}, ...); */
#define P2E_REGISTER(...)                                               \
    P2E_TABLE_BEGIN                                                     \
    P2E_EXPORT const P2eBehaviour p2e_behaviours[] = {__VA_ARGS__};     \
    P2E_TABLE_END                                                       \
    P2E_EXPORT const uint32_t p2e_behaviour_count = (uint32_t)(sizeof p2e_behaviours / sizeof p2e_behaviours[0])
extern P2E_EXPORT const P2eBehaviour p2e_behaviours[];
extern P2E_EXPORT const uint32_t p2e_behaviour_count;

/* Platform: call after p2e_world_init. Returns how many scripts name a
 * behaviour that is not in the table; those do nothing. */
uint32_t p2e_world_bind(P2eWorld *w, const P2eBehaviour *behaviours, uint32_t count, P2eGame *game);

/* --- Input ----------------------------------------------------------------- */
const P2eInput *p2e_input(const P2eWorld *w);
uint32_t p2e_pressed(const P2eWorld *w); /* buttons that went down this step */

/* --- Actors and views ------------------------------------------------------ */
/* A server drives up to two players (p2e/actors.h). Slot 0 is the player of
 * the calls above and below, which keep meaning slot 0. */
uint32_t p2e_actor_count(const P2eWorld *w); /* 1 without an actor set */
/* A slot beyond the count has no entity (P2E_NONE), a neutral input and no
 * presses; aim and place return 0 for it. */
uint32_t p2e_actor_entity(const P2eWorld *w, uint32_t slot);
const P2eInput *p2e_actor_input(const P2eWorld *w, uint32_t slot);
uint32_t p2e_actor_pressed(const P2eWorld *w, uint32_t slot);
/* As p2e_aim and p2e_place_fps_player, for one slot. */
int p2e_actor_aim(const P2eWorld *w, uint32_t slot, float origin[3], float direction[3]);
int p2e_actor_place(P2eWorld *w, uint32_t slot, const float eye[3], float yaw);

/* For view behaviours: whose eyes to draw for (0 in single player), and the
 * entity whose camera to look through. P2E_NONE, an entity without a camera
 * or a disabled one falls back to the first enabled camera. */
uint32_t p2e_view_slot(const P2eWorld *w);
void p2e_set_camera(P2eWorld *w, uint32_t entity);

/* --- Menu focus ------------------------------------------------------------ */
#define P2E_MENU_ITEMS 32u
#define P2E_EVENT_ACTIVATE p2e_hash("p2e.activate")
/* Call once per step. D-pad edges move between the first 32 enabled tagged
 * entities in canvas x/y. CROSS queues a zero-valued activation and returns
 * its target unless focus moved. All other calls return P2E_NONE. */
uint32_t p2e_menu_update(P2eWorld *w, uint32_t tag, const uint8_t highlight[4]);
/* The same, moved by actor `slot`'s new presses (slot 0 is p2e_menu_update). */
uint32_t p2e_actor_menu_update(P2eWorld *w, uint32_t slot, uint32_t tag, const uint8_t highlight[4]);
/* Whether actor `slot`'s body overlaps the trigger box of `entity`. The runtime
 * fires triggers for the primary player only; a script uses this for another. */
int p2e_actor_inside(const P2eWorld *w, uint32_t slot, uint32_t entity);
uint32_t p2e_focused(const P2eWorld *w);
/* Explicitly sets menu focus to an enabled entity, or P2E_NONE to clear it. */
void p2e_set_focus(P2eWorld *w, uint32_t entity);
/* As p2e_menu_update / p2e_actor_menu_update, remembering the last focused item
 * per tag so reopening a hidden menu or switching panels restores focus. */
uint32_t p2e_ui_menu_update(P2eWorld *w, uint32_t tag, const uint8_t highlight[4]);
uint32_t p2e_ui_actor_menu_update(P2eWorld *w, uint32_t slot, uint32_t tag, const uint8_t highlight[4]);

/* --- Runtime UI bindings and panels (transient; never saved) --------------- */
/* Enables or disables player movement and trigger handling without hiding the
 * player entity or its camera, so a HUD menu can take controller input over a
 * live 2D or 3D scene. Defaults to 1 at scene start. */
void p2e_set_player_control(P2eWorld *w, int enabled);
int p2e_player_control(const P2eWorld *w);
/* Non-destructive visibility toggle: shows or hides `entity` (and its visual
 * children, rendering, scripts and menu focus) without resetting transforms,
 * child flags, or script state, and without calling destroy. */
void p2e_set_visible(P2eWorld *w, uint32_t entity, int visible);
int p2e_visible(const P2eWorld *w, uint32_t entity);
/* Shows or hides every entity carrying `panel_tag` (and its subtree). Returns
 * the number of matching root entities updated. */
int p2e_ui_set_panel_visible(P2eWorld *w, const char *panel_tag, int visible);
int p2e_ui_set_panel_visible_id(P2eWorld *w, uint32_t panel_tag, int visible);
int p2e_ui_panel_visible(const P2eWorld *w, const char *panel_tag);
int p2e_ui_panel_visible_id(const P2eWorld *w, uint32_t panel_tag);
/* Runtime value bindings rendered by `{ui:<key>}` tokens in Text widgets and
 * bound progress bar sprites. Unchanged writes are no-ops; values are formatted
 * once on change rather than every frame. Returns 1 on success, 0 if invalid or
 * the fixed binding table (P2E_UI_BINDINGS) is full. */
int p2e_ui_set_int(P2eWorld *w, const char *key, int32_t value);
int p2e_ui_set_int_id(P2eWorld *w, uint32_t key, int32_t value);
int p2e_ui_set_float(P2eWorld *w, const char *key, float value, int decimals);
int p2e_ui_set_float_id(P2eWorld *w, uint32_t key, float value, int decimals);
int p2e_ui_set_text(P2eWorld *w, const char *key, const char *text);
int p2e_ui_set_text_id(P2eWorld *w, uint32_t key, const char *text);
/* Clamps progress to [0, 1] (non-finite becomes 0), formats as "0%".."100%",
 * and updates any sprite bound to `key` via p2e_ui_bind_bar. */
int p2e_ui_set_progress(P2eWorld *w, const char *key, float value);
int p2e_ui_set_progress_id(P2eWorld *w, uint32_t key, float value);
int p2e_ui_get_int(const P2eWorld *w, const char *key, int32_t *out);
float p2e_ui_get_progress(const P2eWorld *w, const char *key);
const char *p2e_ui_get_text(const P2eWorld *w, const char *key);
const char *p2e_ui_get_text_id(const P2eWorld *w, uint32_t key);
/* Binds a Sprite entity to a progress key so its horizontal fill scales from
 * its authored left edge whenever that key changes. */
int p2e_ui_bind_bar(P2eWorld *w, uint32_t entity, const char *key);
int p2e_ui_bind_bar_id(P2eWorld *w, uint32_t entity, uint32_t key);
/* Unbinds a Sprite entity previously linked with p2e_ui_bind_bar, reclaiming
 * its bar slot. Returns 1 if unbound, 0 if not bound. */
int p2e_ui_unbind_bar(P2eWorld *w, uint32_t entity);
/* Directly sets a Sprite entity's left-anchored horizontal fill [0, 1]. */
int p2e_ui_set_bar(P2eWorld *w, uint32_t entity, float progress);
/* Removes a single runtime UI binding and reclaims its slot. Text tokens for
 * the removed key render empty; bound bars stay linked and re-sync if the key
 * is created again. Returns 1 if removed, 0 if missing or invalid. */
int p2e_ui_remove_binding(P2eWorld *w, const char *key);
int p2e_ui_remove_binding_id(P2eWorld *w, uint32_t key);
/* Sets the active binding group applied to newly created bindings until reset
 * with NULL or "". When no group is active, string-keyed setters automatically
 * tag dotted keys ("group.field") with p2e_hash("group"). */
void p2e_ui_set_group(P2eWorld *w, const char *group);
void p2e_ui_set_group_id(P2eWorld *w, uint32_t group);
/* Removes every binding belonging to `group` and reclaims their slots without
 * affecting other bindings or persistent variables. Returns the count removed. */
int p2e_ui_clear_group(P2eWorld *w, const char *group);
int p2e_ui_clear_group_id(P2eWorld *w, uint32_t group);
/* Returns 1 if a runtime UI binding currently exists for `key`, 0 otherwise. */
int p2e_ui_has_binding(const P2eWorld *w, const char *key);
int p2e_ui_has_binding_id(const P2eWorld *w, uint32_t key);
/* Returns the number of currently active runtime UI bindings (0..P2E_UI_BINDINGS). */
uint32_t p2e_ui_binding_count(const P2eWorld *w);
/* Clears remembered menu focus for `tag` (or all remembered focus slots when
 * `tag` is 0), reclaiming the focus slot. */
void p2e_ui_clear_focus(P2eWorld *w, uint32_t tag);
/* Clears all runtime UI bindings, bar links and remembered panel focus. */
void p2e_ui_clear(P2eWorld *w);

/* --- Entities. Calls with an out-of-range entity do nothing. --------------- */
uint32_t p2e_entity_count(const P2eWorld *w);
/* Local position (x,y,z); 2D entities use canvas pixels, +y down. NULL if out of range. */
float *p2e_position(P2eWorld *w, uint32_t entity);
void p2e_world_position(const P2eWorld *w, uint32_t entity, float out[3]); /* as of the last transform update */
/* Local scale (x,y,z), which children inherit. NULL if out of range. */
float *p2e_scale(P2eWorld *w, uint32_t entity);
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
/* Puts an entity on a surface: at `point` (world), its front (+Z, the face of
 * the built-in Quad) along `normal`, lifted off along it by `lift` metres. Its
 * top keeps to +Y; on a floor or a ceiling it points to -Z. The scale stays. A
 * parent is allowed for, as of the last transform update; a parent with unequal
 * or negative scale skews the result. Sets local position and rotation, which
 * take effect with the next transform update. Returns 0, changing nothing, for
 * an entity out of range, a normal of no length, a negative lift or a value
 * that is not finite. */
int p2e_place_on_surface(P2eWorld *w, uint32_t entity, const float point[3], const float normal[3], float lift);

/* --- Collision, between entities that have triggers ------------------------ */
int p2e_overlap(const P2eWorld *w, uint32_t a, uint32_t b);
/* The first enabled entity with `tag` overlapping `entity`, or P2E_NONE. */
uint32_t p2e_touching(const P2eWorld *w, uint32_t entity, uint32_t tag);

/* --- Player ---------------------------------------------------------------- */
uint32_t p2e_player(const P2eWorld *w); /* entity, or P2E_NONE */
void p2e_hurt_player(P2eWorld *w);      /* sends it back to the start or checkpoint */
void p2e_checkpoint(P2eWorld *w);       /* respawn here from now on, until the scene restarts */

/* Set an unparented first-person player's eye and yaw (radians, zero looks
 * down -Z). Levels the view and clears vertical motion. Returns 0 on invalid
 * input or without an FPS player. The authored fall recovery point stays set. */
int p2e_place_fps_player(P2eWorld *w, const float eye[3], float yaw);

/* --- Combat ---------------------------------------------------------------- */
/* An entity with a maximum health above 0 is a target; 0, the initial value,
 * is not. Health is at most 65535. p2e_activate and p2e_spawn refill it, a
 * scene change or restart clears it, and it is not saved. */
#define P2E_EVENT_DAMAGED p2e_hash("p2e.damaged") /* value: the health removed */
#define P2E_EVENT_DIED p2e_hash("p2e.died")       /* once, on reaching 0 */
/* Sets the current and the maximum health. */
void p2e_set_health(P2eWorld *w, uint32_t entity, uint32_t max);
uint32_t p2e_health(const P2eWorld *w, uint32_t entity); /* 0: dead or not a target */
uint32_t p2e_health_max(const P2eWorld *w, uint32_t entity);
/* Adds up to the maximum. Does nothing to the dead. */
void p2e_heal(P2eWorld *w, uint32_t entity, uint32_t amount);
/* Subtracts, stopping at 0, sends the events to the entity and returns what is
 * left. Does nothing to a disabled, dead or non-target entity. Nothing is
 * despawned. The event queue is bounded: a script that must not miss a death
 * also checks p2e_health. */
uint32_t p2e_damage(P2eWorld *w, uint32_t entity, uint32_t amount);

typedef struct P2eShot {
    float fraction;            /* of the reach */
    float point[3], normal[3]; /* a ray starting inside a box has a zero normal */
    uint32_t target;           /* the living target hit, or P2E_NONE for geometry */
} P2eShot;

/* The nearest of the static triangles, the enabled moving boxes and the
 * trigger boxes of living, enabled targets, skipping both boxes of `ignore`
 * (P2E_NONE skips nothing). A moving box of a living target is that target. On
 * an exact tie a target wins over geometry, then the lower entity index. Boxes
 * are where the last transform update left them. Input limits are those of
 * p2e_query_ray, and every pointer is required; `shot` is cleared unless the
 * result is a hit. */
P2eQueryResult p2e_hitscan(const P2eWorld *w, const float origin[3], const float direction[3], float reach,
                           uint32_t ignore, P2eShot *shot);
/* A shot fired by the person in actor slot `slot`. A network server judges it
 * against what that person saw (p2e/lagcomp.h); otherwise it is p2e_hitscan. */
P2eQueryResult p2e_actor_hitscan(const P2eWorld *w, uint32_t slot, const float origin[3],
                                 const float direction[3], float reach, uint32_t ignore, P2eShot *shot);

/* The boxes a shot tests: the moving colliders, then the trigger boxes. */
uint32_t p2e_shot_boxes(const P2eWorld *w);
/* Box `box` as it is now, and its entity. Returns 0 when a shot passes it by:
 * disabled, or a trigger without a living target. */
int p2e_shot_box(const P2eWorld *w, uint32_t box, float lo[3], float hi[3], uint32_t *entity);
/* Where box `box` was, in place of where it is. `present` is p2e_shot_box's
 * answer, and lo and hi hold that box when it is 1. Returns whether the shot
 * tests the box left in lo and hi. */
typedef int (*P2eShotPose)(void *context, uint32_t box, uint32_t entity, float lo[3], float hi[3], int present);
/* p2e_hitscan against the posed boxes, `pose` NULL for none. Static triangles
 * are tested as they are, and a present box that is no living target blocks
 * where it is now as well: a posed shot never passes a wall. */
P2eQueryResult p2e_hitscan_posed(const P2eWorld *w, const float origin[3], const float direction[3], float reach,
                                 uint32_t ignore, P2eShotPose pose, void *context, P2eShot *shot);
/* The first-person eye and unit look direction. Returns 0, writing nothing, in
 * a scene without a first-person player. */
int p2e_aim(const P2eWorld *w, float origin[3], float direction[3]);

/* --- Navigation ------------------------------------------------------------ */
/* In first-person scenes with the navigation setting. A path belongs to an
 * entity, one each. At most P2E_NAV_REQUESTS entities hold one at a time: a
 * path stays until p2e_path_cancel, or until its entity is despawned or
 * disabled. Queued requests are searched in the order they were made, one at a
 * time, with at most P2E_NAV_EXPANSIONS node expansions in each step. */
#define P2E_NAV_REQUESTS 8u
#define P2E_NAV_EXPANSIONS 128u
#define P2E_NAV_OPEN 4096u      /* entries in the open list */
#define P2E_NAV_WAYPOINTS 64u   /* turns of one path, its end included */

typedef enum P2ePathStatus {
    P2E_PATH_IDLE,         /* the entity has no request */
    P2E_PATH_PENDING,      /* queued or being searched */
    P2E_PATH_READY,
    P2E_PATH_NONE,         /* an end is not near walkable floor, or nothing joins them */
    P2E_PATH_OPEN_LIMIT,   /* the search filled the open list */
    P2E_PATH_LENGTH_LIMIT, /* the way has more than P2E_NAV_WAYPOINTS turns */
    /* Only p2e_path_request returns these; nothing changes. */
    P2E_PATH_BUSY,         /* the entity's earlier request is still pending */
    P2E_PATH_FULL,         /* P2E_NAV_REQUESTS other entities hold a path */
    P2E_PATH_UNAVAILABLE   /* no grid, a disabled or unknown entity, or a bad point */
} P2ePathStatus;

/* Asks for a way from `from` to `to` for `owner`: P2E_PATH_PENDING if it is
 * accepted. Heights are ignored: the grid has one floor at each place. `from`
 * should be where the entity is. */
P2ePathStatus p2e_path_request(P2eWorld *w, uint32_t owner, const float from[3], const float to[3]);
P2ePathStatus p2e_path_status(const P2eWorld *w, uint32_t owner);
/* The waypoints of the last path found, 0 if there is none. A waypoint is a
 * point on the floor where the way turns; the last one is its end. */
uint32_t p2e_path_count(const P2eWorld *w, uint32_t owner);
int p2e_path_waypoint(const P2eWorld *w, uint32_t owner, uint32_t index, float out[3]);
void p2e_path_cancel(P2eWorld *w, uint32_t owner);
/* One step of `owner` along its path at `speed` units per second, keeping its
 * height above the floor of the cell it is in. The entity must have no parent.
 * Returns 1 once it is at the end of the path, 0 on the way or without one.
 * In the step a new path was asked for it goes on along the earlier one; if
 * that search takes longer, it holds still until the answer.
 * Nothing else stops it: the grid keeps a path clear of static geometry to
 * about half a cell, not of moving boxes or other entities. */
int p2e_path_follow(P2eWorld *w, uint32_t owner, float speed, float dt);

/* --- Events and timers ----------------------------------------------------- */
void p2e_send(P2eWorld *w, uint32_t target, uint32_t name, int32_t value);
/* Sends `name` to `entity` after `seconds`, then every `seconds` if `repeat`.
 * Replaces a timer with the same entity and name. */
void p2e_timer(P2eWorld *w, uint32_t entity, uint32_t name, float seconds, int repeat);
void p2e_cancel_timer(P2eWorld *w, uint32_t entity, uint32_t name);

/* --- Game state, saves, scenes --------------------------------------------- */
int32_t p2e_var(const P2eWorld *w, uint32_t index);
void p2e_set_var(P2eWorld *w, uint32_t index, int32_t value);

/* Game data names are p2e_hash(name). Lookup returns P2E_NONE if missing.
 * Equip replaces the current item in its authored slot. Taking the final
 * copy clears that slot. p2e_equipped returns the equipped item's name hash
 * and reports success through its return value. */
uint32_t p2e_item_lookup(const P2eWorld *w, uint32_t name);
uint32_t p2e_item_count(const P2eWorld *w, uint32_t name);
uint32_t p2e_item_give(P2eWorld *w, uint32_t name, uint32_t count);
uint32_t p2e_item_take(P2eWorld *w, uint32_t name, uint32_t count);
int p2e_equip(P2eWorld *w, uint32_t name);
int p2e_equipped(const P2eWorld *w, uint32_t slot, uint32_t *name);
/* The name hash of the index-th held item, from 0, in the order the {n1} to
 * {n8} text tokens show them, so a menu row can act on what it shows. Returns
 * zero, writing nothing, past the last held item. */
int p2e_item_held(const P2eWorld *w, uint32_t index, uint32_t *name);
/* Returns P2E_NONE for an unknown quest, otherwise 0, an authored stage,
 * or 255 (done). Set returns zero for an unknown quest or invalid stage. */
uint32_t p2e_quest_stage(const P2eWorld *w, uint32_t name);
int p2e_set_quest_stage(P2eWorld *w, uint32_t name, uint32_t stage);

/* A conversation starts at node zero. Starting while another conversation
 * is open fails. Available choice indices are zero-based and reevaluated
 * at each call. Scripts can show and focus the matching Text entities. */
#define P2E_EVENT_DIALOGUE_END p2e_hash("p2e.dialogue_end")
int p2e_dialogue_start(P2eWorld *w, uint32_t entity, uint32_t name);
int p2e_dialogue_open(const P2eWorld *w);
uint32_t p2e_dialogue_choices(const P2eWorld *w);
int p2e_dialogue_choose(P2eWorld *w, uint32_t choice);
int p2e_dialogue_advance(P2eWorld *w);
int p2e_dialogue_close(P2eWorld *w);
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

/* --- Sound ----------------------------------------------------------------- */
/* At most P2E_MAX_SOUND_EVENTS requests are kept a frame: when full, one of
 * higher priority replaces the latest queued one of the lowest. Each effect
 * takes one of 16 voices. With none free it takes the one of lowest priority,
 * the oldest among equals, unless that one's priority is higher. A looping
 * sound (music) is not an effect and is ignored. A volume or pan that is not a
 * number drops the request. */
/* Volume 1, centred, priority 128. */
void p2e_play_sound(P2eWorld *w, uint32_t sound_entry);
/* volume 0 to 1, pan -1 (left) to 1 (right), priority 0 to 255: higher matters
 * more. Values outside a range are clamped. */
void p2e_play_sound_ex(P2eWorld *w, uint32_t sound_entry, float volume, float pan, int priority);
/* A sound at a world position. Its volume falls linearly from the listener to
 * nothing at `range`, and beyond that it is not played. In a scene seen through
 * a camera the listener is that camera and the pan follows its right axis,
 * easing to the centre within one unit. Otherwise the position is in canvas
 * pixels (give z as 0), the listener is the centre of the screen and a source
 * at a side edge or further is hard left or right. Volume and pan are fixed
 * when the sound starts: it does not follow its source. */
void p2e_play_sound_at(P2eWorld *w, uint32_t sound_entry, const float position[3], float range, int priority);
/* 0 to 1, full until set. Kept across scene changes, and applies to sounds
 * already playing. Not saved. */
/* A sound asset with its Loops setting on plays as a loop: it repeats until it
 * is stopped, it loses its voice or the scene is left. A scene has at most
 * P2E_MAX_LOOPS (8). Volume, pan and priority are as above. Returns a handle,
 * or 0: the entry is not a resident looping sound, every loop is in use, or a
 * value is not a number (for a position, a range of 0 or less too).
 *
 * A loop takes a free voice or one of strictly lower priority. Without one it
 * keeps its handle and starts from the beginning when it gets one. */
uint32_t p2e_loop_sound(P2eWorld *w, uint32_t sound_entry, float volume, float pan, int priority);
/* At a position, heard from the listener of p2e_play_sound_at and following
 * both in every frame. Beyond `range` it is silent and keeps its voice. */
uint32_t p2e_loop_sound_at(P2eWorld *w, uint32_t sound_entry, const float position[3], float range, int priority);
/* A handle that is 0, stopped or from an earlier scene does nothing, and so
 * does a value that is not a number. Handles are not saved or replicated. */
void p2e_loop_set_level(P2eWorld *w, uint32_t loop, float volume, float pan); /* not for a positional loop */
void p2e_loop_set_position(P2eWorld *w, uint32_t loop, const float position[3]); /* a positional loop only */
void p2e_loop_set_pitch(P2eWorld *w, uint32_t loop, float pitch); /* 0.5 to 2 times the sound's rate */
void p2e_loop_stop(P2eWorld *w, uint32_t loop);
void p2e_set_effects_volume(P2eWorld *w, float volume);
void p2e_set_music_volume(P2eWorld *w, float volume);

/* --- Presentation ---------------------------------------------------------- */
/* Keyframe animation of an entity: play from the start, or stop where it is. */
void p2e_play(P2eWorld *w, uint32_t entity);
void p2e_stop(P2eWorld *w, uint32_t entity);
int p2e_playing(const P2eWorld *w, uint32_t entity);
/* Forces a sprite sheet clip (P2E_CLIP_*) on an animated sprite; P2E_NONE releases it. */
void p2e_set_clip(P2eWorld *w, uint32_t entity, uint32_t clip);

/* --- World sectors (the `sectors` feature) -------------------------------- */
/* An entity with a Sector component holds it and everything below it: their
 * meshes and textures are in memory only near the camera. While a sector is not
 * loaded its content behaves as disabled; the sector entity's own scripts keep
 * running. A desktop build loads in the step after the sector is wanted, the
 * console when the data has arrived: follow the events, do not count steps.
 * Both go to the sector entity's scripts, `value` being the sector's number. */
#define P2E_EVENT_SECTOR_LOADED p2e_hash("p2e.sector_loaded")
#define P2E_EVENT_SECTOR_RELEASED p2e_hash("p2e.sector_released")
typedef enum P2eSectorState {
    P2E_SECTOR_NONE,     /* the entity has no Sector component */
    P2E_SECTOR_UNLOADED,
    P2E_SECTOR_LOADING,  /* wanted, its data on the way */
    P2E_SECTOR_LOADED,
    P2E_SECTOR_FAILED    /* reading it failed: tried again once no longer wanted */
} P2eSectorState;
P2eSectorState p2e_sector_state(const P2eWorld *w, uint32_t entity);
/* Keeps a sector wanted, wherever the camera is, until unpinned: to load it
 * early. When more are wanted than there are slots the nearest centres still
 * win. Pins are not saved. Returns 0 for an entity without a Sector component. */
int p2e_sector_pin(P2eWorld *w, uint32_t entity, int pinned);

/* --- Skeletal animation (the `skinning` feature) --------------------------- */
/* For an entity with a Skin component. A clip is named by p2e_hash of its name
 * in the glTF file. Clips are not saved; p2e_activate starts them over. */
/* Plays a clip from its start, blending over from the current one for
 * `blend_seconds` (0: at once, at most 10). Asking for the clip that is already
 * playing and not finished only changes whether it loops, so a script may ask
 * in every step. Returns 0, doing nothing, for an entity without a skin or a
 * clip its skin does not have. */
int p2e_skin_play(P2eWorld *w, uint32_t entity, uint32_t clip, float blend_seconds, int loop);
/* The hash of the current clip's name; 0 without a skin or clips. */
uint32_t p2e_skin_clip(const P2eWorld *w, uint32_t entity);
/* Nonzero once a clip that does not loop holds its last frame. */
int p2e_skin_finished(const P2eWorld *w, uint32_t entity);
/* 1 is the authored rate, 0 holds the pose, at most 16. Returns 0 without a
 * skin or for a speed outside that range. */
int p2e_skin_set_speed(P2eWorld *w, uint32_t entity, float speed);
/* With the Skin component's Root motion option the character stays on its
 * entity, and this is how far its root joint moved in the last step, horizontally
 * in the model, turned and scaled into world space. It carries on round a loop
 * and is weighted over a blend. Nothing is moved: a script adds it to the
 * entity, or does not. Returns 0, writing zeroes, for an entity without a skin
 * or without the option.
 *
 * Events authored on the Skin component need no call: the entity's scripts get
 * them in `event`, `name` being p2e_hash of the event's name and `target` the
 * entity, at the end of the step in which the playing clip passed their time. */
int p2e_skin_root_motion(const P2eWorld *w, uint32_t entity, float out[3]);

/* --- Particles (the `particles` feature) ---------------------------------- */
/* For an entity with a Particle emitter component. A disabled or unloaded
 * emitter has no particles and ignores these calls; enabling it starts it over,
 * with its own settings. Particles are not saved. */
/* Asks for `count` particles, born at the end of this step where the entity
 * then is. Returns how many there is room for: the emitter's maximum is never
 * passed. */
uint32_t p2e_emit(P2eWorld *w, uint32_t entity, uint32_t count);
/* Turns emission at the emitter's rate on or off. Living particles stay. */
void p2e_emission(P2eWorld *w, uint32_t entity, int on);
/* The living particles, and those asked for in this step. */
uint32_t p2e_particle_count(const P2eWorld *w, uint32_t entity);

/* --- Vehicles and races (the `vehicles` feature, C22) ---------------------- */
/* Everything about one vehicle, in one plain struct that a later snapshot can
 * carry. It is not saved. Times are steps of 1/60 s. Scripts read it through
 * p2e_vehicle and change it only with the calls below. */
typedef struct P2eVehicleState {
    uint32_t entity;
    float position[3]; /* the centre of its collision sphere, in the world */
    float velocity[3]; /* metres a second; y is only used off the ground */
    float yaw;         /* heading in radians: 0 looks along -Z, more turns left */
    float up[3];       /* the ground it tilts with */
    float throttle, brake, steer; /* what its driver asks for; steer 1 is right */
    uint8_t handbrake;
    uint8_t grounded;
    uint8_t control;   /* 0: scripts took it away, and the driver is not heard */
    uint8_t wrong_way; /* driving against the track for half a second */
    /* The race. */
    uint32_t lap;        /* laps completed */
    uint32_t checkpoint; /* the next one to cross; 0 is the start and finish line */
    uint32_t place;      /* 1 leads; 0 in a scene without a track */
    uint32_t lap_steps;  /* of the lap under way */
    uint32_t last_lap_steps, best_lap_steps; /* 0 until a lap is done */
    uint32_t finish_steps; /* 0 until finished, then since it first had control */
    uint32_t race_steps;   /* since it first had control, until it finished */
    /* Of the race rules and the computer driver. */
    uint32_t point; /* the nearest track point */
    uint32_t wrong_steps, stuck_steps, reverse_steps, stall_steps;
    float best_progress; /* metres of track, laps included */
    uint32_t best_point; /* where it was then: where it is put back */
} P2eVehicleState;

/* Sent to the vehicle's own entity. A lap that counts sends CHECKPOINT for the
 * line (value 0), then LAP, then FINISH if it was the last. */
#define P2E_EVENT_CHECKPOINT p2e_hash("p2e.checkpoint") /* value: the checkpoint */
#define P2E_EVENT_LAP p2e_hash("p2e.lap")               /* value: laps completed */
#define P2E_EVENT_FINISH p2e_hash("p2e.finish")         /* value: the place */

/* NULL for an entity without a Vehicle component. Valid as long as the world. */
const P2eVehicleState *p2e_vehicle(const P2eWorld *w, uint32_t entity);
/* The controls of a script-driven vehicle, held until changed: throttle and
 * brake 0 to 1 (values are clamped to -1..1 and a negative one is nothing),
 * steer -1 (left) to 1 (right). Returns 0, changing nothing, for a vehicle that
 * the pad or the computer drives, or a value that is not a number. */
int p2e_vehicle_drive(P2eWorld *w, uint32_t entity, float throttle, float brake, float steer, int handbrake);
/* Takes control from a vehicle's driver (0) or gives it back, for a countdown:
 * without it the vehicle coasts to a stop. The race clock of a vehicle starts
 * at the first step it has control. Returns 0 without a vehicle. */
int p2e_vehicle_control(P2eWorld *w, uint32_t entity, int on);
/* Forward speed in metres a second, negative when reversing. */
float p2e_vehicle_speed(const P2eWorld *w, uint32_t entity);
/* The scene's laps and checkpoints; 0 without a track. */
uint32_t p2e_race_laps(const P2eWorld *w);
uint32_t p2e_race_checkpoints(const P2eWorld *w);
/* Network play (netrace; none of these changes the step itself). A client keeps its own copy of a
 * vehicle's state to predict with: it is made from a snapshot, run on with `advance` and shown
 * with `pose`. `state->entity` names the vehicle; every call returns 0 for one that has none. */
/* Replace the world's state of the vehicle (the whole of it) and nothing else. */
int p2e_vehicle_restore(P2eWorld *w, const P2eVehicleState *state);
/* One 1/60 s step of the movement alone (the controls and `control` in *state): the level and
 * gravity, not other vehicles, the race or a fall out of the level. Returns 1 if it ran. */
int p2e_vehicle_advance(P2eWorld *w, P2eVehicleState *state);
/* Put the vehicle's entity where *state says (call p2e_world_transforms afterwards). */
int p2e_vehicle_pose(P2eWorld *w, const P2eVehicleState *state);
/* The computer driver's controls for the next step, written into *state's throttle, brake,
 * steer and handbrake as it would for a vehicle of its own. */
int p2e_vehicle_computer(P2eWorld *w, P2eVehicleState *state, float skill);
/* Moves a copy of a state along the track as the race does the world's own: its nearest point and the
 * gates and laps that its movement from `was` (its position a step ago) went through. Nothing is sent. */
int p2e_vehicle_follow(P2eWorld *w, P2eVehicleState *state, const float was[3]);
/* The same for a script-driven vehicle of the world: its controls stay until changed, so a
 * server calls this once before each step for the vehicles it gives to the computer. */
int p2e_vehicle_autodrive(P2eWorld *w, uint32_t entity);
/* The direction of a gate across the track at `at`, between the points before
 * and after it, level and of length 1. Engine code and the editor use it. */
void p2e_track_direction(const float previous[3], const float at[3], const float next[3], float out[3]);

#ifdef __cplusplus
}
#endif
#endif
