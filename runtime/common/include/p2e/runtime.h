/* Portable runtime, shared by the desktop preview and the PS2. C99, no heap,
 * no file I/O: the platform loads bytes and supplies all memory. */
#ifndef P2E_RUNTIME_H
#define P2E_RUNTIME_H

#include <stddef.h>
#include "p2e/format.h"
#include "p2e/data.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A build without the `sectors` feature links none of it. */
#ifndef P2E_FEATURE_SECTORS
#define P2E_FEATURE_SECTORS 1
#endif
/* Nor one without `particles` any of those. */
#ifndef P2E_FEATURE_PARTICLES
#define P2E_FEATURE_PARTICLES 1
#endif
/* Nor one without `vehicles` cars, races or chase cameras. */
#ifndef P2E_FEATURE_VEHICLES
#define P2E_FEATURE_VEHICLES 1
#endif

#define P2E_CANVAS_WIDTH 640
#define P2E_CANVAS_HEIGHT 448
#define P2E_MAX_QUADS_PER_DRAW 64u
#define P2E_MAX_SOUND_EVENTS 8u
#define P2E_MAX_LOOPS 8u
/* Full volume of a sound request or a volume bus. */
#define P2E_GAIN_ONE 4096u
#define P2E_BUS_EFFECTS 0u
#define P2E_BUS_MUSIC 1u

/* DualShock 2 button bits, as libpad orders them. */
#define P2E_PAD_SELECT 0x0001u
#define P2E_PAD_START 0x0008u
#define P2E_PAD_UP 0x0010u
#define P2E_PAD_RIGHT 0x0020u
#define P2E_PAD_DOWN 0x0040u
#define P2E_PAD_LEFT 0x0080u
#define P2E_PAD_L1 0x0400u
#define P2E_PAD_R1 0x0800u
#define P2E_PAD_TRIANGLE 0x1000u
#define P2E_PAD_CIRCLE 0x2000u
#define P2E_PAD_CROSS 0x4000u
#define P2E_PAD_SQUARE 0x8000u

typedef enum P2eResult {
    P2E_OK = 0,
    P2E_ERR_ALIGNMENT,
    P2E_ERR_FORMAT,   /* bad magic, truncated or inconsistent data */
    P2E_ERR_VERSION,
    P2E_ERR_LIMIT,    /* exceeds a P2E_MAX_* capacity */
    P2E_ERR_MEMORY,   /* arena too small */
    P2E_ERR_NOT_LOADED /* the scene's group is not in memory */
} P2eResult;

/* Expands a validated texture blob of any format to width*height RGBA8, alpha
 * still GS-native. For host tools; the PS2 uploads the indexed data as it is. */
void p2e_texture_rgba(const void *texture_blob, uint8_t *rgba);
const char *p2e_result_string(P2eResult r);

/* A validated view over a loaded PAK. The bytes must outlive it. */
typedef struct P2ePak {
    const uint8_t *data;
    const P2ePakHeader *header;
    const P2ePakEntry *entries;
    size_t size;          /* bytes at `data` */
    const uint8_t *group; /* the group loaded with p2e_pak_load_group, or NULL */
    uint32_t group_offset, group_size;
    /* The sector groups in memory, by slot (p2e_pak_place_sector). */
    struct {
        const uint8_t *data; /* NULL: the slot holds nothing */
        uint32_t offset, size;
    } sector[P2E_MAX_SECTOR_SLOTS];
    P2eData game_data;
} P2ePak;

/* `data` must be P2E_ALIGN aligned and hold the whole file, or exactly the
 * resident part (header->resident_size); any other length is cut short. With the
 * whole file no group ever needs loading. Validates every offset, size and
 * reference of what it is given; after P2E_OK the accessors below need no
 * further checks. */
P2eResult p2e_pak_open(P2ePak *pak, const void *data, size_t size);
/* After open, check the cooked requirements against this build's P2E_MODULE_* bits. */
static inline int p2e_pak_supported(const P2ePak *pak, uint32_t modules)
{
    return (pak->header->required_modules & ~modules) == 0;
}
/* Resident even before loading a group. Entity IDs are scoped to the scene
 * asset. Invalid scene or missing entity returns 0 (ID) or P2E_NONE (index). */
uint64_t p2e_pak_entity_id(const P2ePak *pak, uint32_t scene_entry, uint32_t index);
uint32_t p2e_pak_entity_index(const P2ePak *pak, uint32_t scene_entry, uint64_t id);
/* NULL for an asset that is not in memory: in a group that is not loaded. A
 * streamed sound's blob is its header alone. */
const void *p2e_pak_blob(const P2ePak *pak, uint32_t entry);
/* The part of the file a scene needs besides the resident part; 0, 0 if none. */
void p2e_pak_scene_group(const P2ePak *pak, uint32_t scene_entry, uint32_t *offset, uint32_t *size);
/* `bytes` holds that part of the file, P2E_ALIGN aligned, and must stay until
 * another group replaces it. Validates its assets. No world of the previous
 * group's scene may be used afterwards. */
P2eResult p2e_pak_load_group(P2ePak *pak, uint32_t scene_entry, const void *bytes);
/* Sets used[entry] to 1 for every texture the scene draws with and 0 for every
 * other entry, so a platform can keep only those in video memory. Textures of
 * sector groups are left out: they come and go with their sectors. */
void p2e_pak_scene_textures(const P2ePak *pak, uint32_t scene_entry, uint8_t used[P2E_MAX_ASSETS]);

/* --- Sector groups (C20) --------------------------------------------------- */
/* Called by a check after each run of at most P2E_CHECK_SLICE vertices, so a
 * platform that checks on a loading thread can leave time to the frame. */
#define P2E_CHECK_SLICE 1024u
typedef void (*P2ePace)(void *ctx, uint32_t vertices);
/* Checks that `bytes` (P2E_ALIGN aligned) holds sector `sector`'s group of the
 * scene: every asset, the vertices against their culling spheres, the skins
 * that use a mesh of it and the video memory the record promises. Reads only
 * `bytes`, the resident part and the scene's loaded group, and writes nothing,
 * so it may run while the game does. `pace` may be NULL. */
P2eResult p2e_pak_check_sector(const P2ePak *pak, uint32_t scene_entry, uint32_t sector, const void *bytes,
                               P2ePace pace, void *ctx);
/* Makes checked bytes the contents of `slot`: p2e_pak_blob then finds the
 * sector's assets. They must stay until the slot is cleared or replaced. */
void p2e_pak_place_sector(P2ePak *pak, uint32_t scene_entry, uint32_t sector, uint32_t slot, const void *bytes);
void p2e_pak_clear_sector(P2ePak *pak, uint32_t slot);

/* Row vectors are not used: matrices are column-major, v' = M v,
 * translation in m[12..14]. Right-handed, +Y up, -Z forward. */
typedef struct P2eMat4 { float m[16]; } P2eMat4;

void p2e_mat4_identity(P2eMat4 *out);
void p2e_mat4_mul(P2eMat4 *out, const P2eMat4 *a, const P2eMat4 *b); /* out = a*b; out may alias */
void p2e_mat4_from_trs(P2eMat4 *out, const float t[3], const float q[4], const float s[3]);
int p2e_mat4_inverse_affine(P2eMat4 *out, const P2eMat4 *m);          /* 0 if singular */

/* Buttons are P2E_PAD_* bits, 1 = held. Axes are -1..1, +y down. */
typedef struct P2eInput {
    uint32_t buttons;
    float left_x, left_y, right_x, right_y;
} P2eInput;

typedef struct P2ePlayerState {
    float velocity[2];
    float spawn[2];
    float coyote, jump_buffer, animation_time;
    uint32_t clip;       /* P2E_CLIP_* */
    uint8_t grounded, facing_left;
    /* First person: eye spawn point, look angles in radians, vertical speed (+up). */
    float spawn3[3];
    float yaw, pitch, spawn_yaw, rise;
    uint32_t warps; /* times it was put somewhere else: what a client must not smooth across */
} P2ePlayerState;

/* State that outlives a scene. The platform owns one, zeroed at boot. */
#define P2E_VARS 256u
#define P2E_SAVE_ENTITIES 64u
#define P2E_SAVE_SCRIPTS 32u
#define P2E_SAVE_SPAWNS 32u
#define P2E_SAVE_ENTITY_BYTES 52u
#define P2E_SAVE_SCRIPT_BYTES 80u
#define P2E_SAVE_SPAWN_BYTES 56u
typedef struct P2eGame {
    int32_t var[P2E_VARS];
    uint32_t request, slot; /* P2E_REQUEST_* from scripts; p2e_save_service clears it */
    uint32_t status;        /* P2E_SAVE_* result of the last request */
    uint32_t loop_serial;   /* counts sound loops, so a handle never returns; not saved */
    float save_cooldown;    /* seconds before another save is accepted */
    uint8_t inventory[P2E_DATA_ITEMS];
    uint8_t stages[P2E_DATA_QUESTS];
    uint8_t equipped[3];   /* item index plus one; zero means empty */
    /* One-shot load, consumed by the next bind for this scene. */
    uint64_t saved_scene;
    uint32_t saved_entity_bytes, saved_script_bytes, saved_spawn_bytes;
    uint8_t saved_entities[P2E_SAVE_ENTITIES * P2E_SAVE_ENTITY_BYTES];
    uint8_t saved_scripts[P2E_SAVE_SCRIPTS * P2E_SAVE_SCRIPT_BYTES];
    uint8_t saved_spawns[P2E_SAVE_SPAWNS * P2E_SAVE_SPAWN_BYTES];
} P2eGame;

#define P2E_MAX_EVENTS 32u
#define P2E_MAX_TIMERS 32u
#ifndef P2E_UI_BINDINGS
#define P2E_UI_BINDINGS 256u
#endif
#ifndef P2E_UI_TEXT_BYTES
#define P2E_UI_TEXT_BYTES 64u
#endif
#ifndef P2E_UI_BARS
#define P2E_UI_BARS 32u
#endif
#ifndef P2E_UI_FOCUS_SLOTS
#define P2E_UI_FOCUS_SLOTS 16u
#endif

/* Sent with p2e_send or by a timer; delivered at the end of a step. */
typedef struct P2eEvent {
    uint32_t name;   /* p2e_hash */
    uint32_t target; /* entity, or P2E_NONE for every script */
    int32_t value;
} P2eEvent;

typedef struct P2eTimer {
    uint32_t name, entity; /* name 0 = free */
    float remaining, period; /* period 0 = once */
} P2eTimer;

typedef struct P2eAnimationState {
    float time;
    uint32_t playing;
} P2eAnimationState;

/* Which behaviours a world runs (p2e/game.h): both in single player, the rules
 * on a server, the views on a client. */
#define P2E_SCRIPTS_ALL 0u
#define P2E_SCRIPTS_RULES 1u
#define P2E_SCRIPTS_VIEW 2u

/* A sound a script or the game asked for. The gains are the request's volume
 * times each side of its pan, in P2E_GAIN_ONE units. */
typedef struct P2eSoundRequest {
    uint32_t sound; /* PAK entry */
    uint16_t left, right;
    uint32_t priority; /* 0 to 255, higher matters more; 32 bits leave no padding */
} P2eSoundRequest;

/* A looping sound a script started (p2e/game.h). The platform gives it a voice
 * while it can (p2e/mixer.h). */
typedef struct P2eLoop {
    uint32_t handle;      /* 0: this place is free */
    uint32_t sound;       /* PAK entry of a resident looping sound */
    float position[3];    /* of a positional loop */
    float range;          /* 0: not positional, and left and right are its gains */
    uint16_t left, right; /* in P2E_GAIN_ONE units */
    uint16_t pitch;       /* of the sound's rate, in P2E_GAIN_ONE units */
    uint16_t priority;    /* 0 to 255 */
} P2eLoop;

struct P2eActorSet;
struct P2eView;
struct P2eBehaviour;
struct P2eScript;
struct P2eUi;
struct P2eWorld;
struct P2eShot;
/* Judges a person's shot for p2e_actor_hitscan; returns a P2eQueryResult. */
typedef int (*P2eShotJudge)(void *context, const struct P2eWorld *w, uint32_t slot, const float origin[3],
                            const float direction[3], float reach, uint32_t ignore, struct P2eShot *shot);

typedef struct P2eWorld {
    const P2ePak *pak;
    const P2eSceneHeader *scene;
    uint32_t scene_entry;
    P2eEntity *entities;   /* mutable copy */
    P2eMat4 *matrices;     /* world transforms */
    uint8_t *visible;      /* enabled, including all ancestors */
    float *activated;      /* per entity: when a switch started its movers, or -1 */

    float time;            /* seconds since the scene started */
    float camera[2];       /* canvas position of the view's top-left, whole pixels */
    float view_size[2];    /* clip size for 2D drawing; the canvas unless an editor zooms out */
    float screen_origin[2]; /* where screen-space items start; 0 unless an editor moves them */
    const struct P2eView *view_override; /* draws through this view instead; editors only */
    uint8_t bind_pose; /* editors only: attached entities sit on the bind pose, as it is drawn */
    uint32_t previous_buttons;
    P2ePlayerState player;
    uint32_t collected, collectibles;

    /* For the platform, after updating: scene to switch to (or P2E_NONE), and
     * sounds to start and volumes to change (p2e/mixer.h). The platform resets
     * sound_count, sound_steps and bus_set once handled. */
    uint32_t next_scene;
    P2eSoundRequest sounds[P2E_MAX_SOUND_EVENTS];
    uint32_t sound_count;
    uint32_t sound_steps;   /* fixed steps run since the platform last mixed */
    uint16_t bus_volume[2]; /* asked for, by P2E_BUS_* */
    uint8_t bus_set;        /* a bit for each entry of bus_volume to apply */
    /* Loops live as long as the scene. The platform reads them every frame. */
    P2eLoop loops[P2E_MAX_LOOPS];
    uint32_t loop_serial; /* handles of a world without a game */

    /* Gameplay: see p2e/game.h. */
    P2eGame *game;         /* may be NULL */
    uint16_t dialogue, dialogue_node; /* dialogue index plus one; zero means closed */
    uint32_t dialogue_owner;
    const struct P2eBehaviour *behaviours;
    uint32_t behaviour_count;
    struct P2eScript *scripts;
    P2eAnimationState *animations;
    uint8_t *clips;        /* per entity: 1 + forced sprite clip, or 0 */
    uint16_t *health;      /* per entity: current, maximum */
    P2eInput input;        /* of the current step */
    P2eEvent events[P2E_MAX_EVENTS];
    uint32_t event_count, dropped_events; /* dropped: the queue or timer table was full */
    P2eTimer timers[P2E_MAX_TIMERS];
    float fade;            /* 0 clear .. 1 black */
    uint32_t pending_scene; /* becomes next_scene when the fade-out ends */
    uint32_t switch_steps;  /* steps the pending switch has been fading out */
    uint32_t menu_focus;    /* entity, or P2E_NONE */
    struct P2eActorSet *actors; /* the bound actor set, or NULL; see p2e/actors.h */
    uint32_t view_camera;   /* entity a script chose to look through, or P2E_NONE */
    /* The 2D camera follows this entity, plus one; 0 is the scene's own. A
     * network client sets it to its own player. */
    uint32_t follow;
    uint8_t script_roles;   /* P2E_SCRIPTS_* */
    uint8_t view_slot;      /* whose eyes the views draw for */
    uint8_t player_control; /* 1: player reads pad/triggers; 0: suspended for menus */
    struct P2eUi *ui;       /* runtime UI bindings, bar links, focus memory; not saved */
    /* How p2e_actor_hitscan judges a person's shot, or NULL. */
    P2eShotJudge shot_judge;
    void *shot_context;
    struct P2eNav *nav;    /* path searches; NULL in a scene without a grid */
    struct P2eSectors *sectors; /* NULL in a scene without sectors */
    struct P2eParticles *particles; /* NULL in a scene without emitters */
    struct P2eVehicles *vehicles;   /* NULL in a scene without vehicles or a track */
    uint32_t nav_expanded; /* node expansions of the last step */
    uint32_t nav_open_limit; /* P2E_NAV_OPEN; a test may lower it */
    uint8_t menu_highlight[4];

    /* Cached so that only what moved is recomputed, and culling stays cheap.
     * World and draw code use these; nothing else should. */
    P2eEntity *posed;      /* what each matrix was computed from */
    uint8_t *moved;        /* per entity: recomputed by the last transform pass */
    uint16_t *instance_of; /* per entity: its mesh instance, or 0xFFFF */
    float *local_spheres;  /* per mesh instance: x, y, z, radius around all its levels of detail */
    float *spheres;        /* the same in the world */
    uint16_t *cluster_of;  /* per mesh instance */
    float *cluster_boxes;  /* per cluster: min x,y,z, max x,y,z; they only grow */

    /* Skeletal animation (p2e/skin.h); NULL in a scene without skins. */
    struct P2eSkinState *skins; /* per record of the skin section */
    uint8_t *skin_of;           /* per mesh instance: 1 + its skin record, or 0 */
    struct P2eSocketState *sockets; /* per record of the socket section, or NULL */
} P2eWorld;

/* Canvas pixels, already clipped to 0..640 x 0..448. u0 > u1 mirrors. */
typedef struct P2eQuad {
    float x0, y0, x1, y1;
    float u0, v0, u1, v1;
} P2eQuad;

/* A rotated sprite; it may reach outside the canvas, so the backend clips. */
typedef struct P2eSpriteDraw {
    uint32_t texture;
    float center[2], size[2];
    float rotation; /* radians, clockwise on screen */
    float uv[4];
    uint8_t color[4];
} P2eSpriteDraw;

/* The 3D view of a frame. The horizontal field of view is 4:3 of the vertical. */
typedef struct P2eView {
    P2eMat4 view; /* world to view */
    float fov_y, near_z, far_z;
    const P2eEnvironment *environment; /* never NULL */
} P2eView;

typedef struct P2eMeshDraw {
    uint32_t mesh, texture, flags; /* entry indices and P2E_MAT_* */
    const P2eMat4 *world;
    const uint8_t *color;
    /* Skinned draws replace the asset's positions and normals (4 floats per
     * vertex) and its bounds: x, y, z, radius in the mesh's space. All three are
     * NULL to draw the asset as it is. */
    const float *positions, *normals, *bounds;
} P2eMeshDraw;

/* The living particles of one emitter (C21), ready to draw: squares, not
 * sorted among themselves, with the emitter's texture and the colours of the
 * moment. Fogged and unlit, blended without writing depth. */
typedef struct P2eParticleDraw {
    uint32_t texture;        /* an entry index, or P2E_NONE */
    uint32_t flags;          /* P2E_MAT_BLEND or P2E_MAT_ADDITIVE, and P2E_MAT_DOUBLE_SIDED */
    int canvas;              /* 0: squares in the world; 1: rectangles of the canvas */
    uint32_t count;          /* particles, at least 1 */
    /* 4 floats and 4 colour bytes per vertex, each stream P2E_ALIGN aligned and
     * unchanged until the frame is drawn. A world particle is 6 vertices,
     * x, y, z, 1, counter-clockwise seen from the camera, with the texture
     * coordinates P2E_PARTICLE_UV. A canvas one is 2, x, y, u, v of its top
     * left and bottom right corners, clipped to the view, of one colour. */
    const float *positions;
    const uint8_t *colors;
    float bounds[4];         /* world: a sphere around all of them, x, y, z, radius */
} P2eParticleDraw;

/* Of the six vertices of a world particle: top left, bottom left, bottom right,
 * then top left, bottom right, top right. */
#define P2E_PARTICLE_UV {{0, 0}, {0, 1}, {1, 1}, {0, 0}, {1, 1}, {1, 0}}

/* Implemented by each platform backend. Frame begin/end, clearing and resource
 * upload belong to the platform, not to this table. */
typedef struct P2eRenderer {
    void *ctx;
    void (*set_view)(void *ctx, const P2eView *view);
    void (*draw_mesh)(void *ctx, const P2eMeshDraw *mesh);
    /* 1..P2E_MAX_QUADS_PER_DRAW quads sharing one texture and tint. */
    void (*draw_quads)(void *ctx, uint32_t texture, const P2eQuad *quads, uint32_t count, const uint8_t color[4]);
    void (*draw_sprite)(void *ctx, const P2eSpriteDraw *sprite);
    /* Room for a skinned mesh of `vertices`: 8 floats each (the position stream,
     * then the normal stream), P2E_ALIGN aligned, not touched again until the
     * frame is drawn. NULL, or returning NULL, draws the bind pose. */
    float *(*skin_streams)(void *ctx, uint32_t vertices);
    /* NULL draws no particles. */
    void (*draw_particles)(void *ctx, const P2eParticleDraw *particles);
} P2eRenderer;

/* One step of the particle emitters alone, so that an editor can show them in a
 * world that does not run. */
void p2e_particles_preview(P2eWorld *world);

size_t p2e_world_memory(const P2ePak *pak, uint32_t scene_entry);
/* Enough arena for whichever scene of the PAK is loaded. */
size_t p2e_pak_world_memory(const P2ePak *pak);
/* `arena` must be P2E_ALIGN aligned and at least p2e_world_memory() bytes. */
P2eResult p2e_world_init(P2eWorld *world, const P2ePak *pak, uint32_t scene_entry, void *arena, size_t arena_size);

/* --- Sectors, the platform's side (C20; scripts use p2e/game.h) ------------ */
/* The world decides which sectors are wanted and gives each a slot. With the
 * whole file in memory it completes the loads itself in the following step, and
 * those of the start view at once. Otherwise the platform reads each sector a
 * slot names, places it with p2e_pak_place_sector and calls p2e_sector_loaded,
 * or p2e_sector_failed after its retries. It does so for the start view before
 * the first frame. */
uint32_t p2e_sector_count(const P2eWorld *world);
const P2eSector *p2e_sector_record(const P2eWorld *world, uint32_t sector);
uint32_t p2e_sector_slots(const P2eWorld *world);
/* The sector a slot belongs to, or P2E_NONE. `ticket` changes every time the
 * slot is given out, also to the same sector again. */
uint32_t p2e_sector_in_slot(const P2eWorld *world, uint32_t slot, uint32_t *ticket);
/* Nonzero while the slot's sector still waits for its data. */
int p2e_sector_waiting(const P2eWorld *world, uint32_t slot);
void p2e_sector_loaded(P2eWorld *world, uint32_t sector); /* its group must be in the PAK */
void p2e_sector_failed(P2eWorld *world, uint32_t sector);
/* On: every sector as loaded, whatever the camera does, as the editor's Scene
 * view shows them. Off: back to what the camera wants, as at the scene's start.
 * Needs the whole file in memory; sends no events. */
void p2e_sector_show_all(P2eWorld *world, int on);
/* For the editor's still views. On: chase cameras behind what they follow, as
 * at the scene's start. Off: where they were authored. */
void p2e_chase_show(P2eWorld *world, int on);
/* One fixed step. */
void p2e_world_update(P2eWorld *world, float dt, const P2eInput *input);
/* The rotation of a first-person actor looking along yaw (zero is -Z) and
 * pitch (up is positive), radians. */
void p2e_look_rotation(float q[4], float yaw, float pitch);
/* For a client that is given the state instead of simulating it. After writing
 * entities, bring the matrices and visibility up to date. */
void p2e_world_transforms(P2eWorld *world);
/* One 1/60 s tick of a client's presentation: the view behaviours only run if
 * script_roles is P2E_SCRIPTS_VIEW. Nothing else moves. */
void p2e_view_update(P2eWorld *world, float dt);
/* Meshes through the first visible camera (opaque first, then blended ones back
 * to front), then 2D items back to front. Returns the number of meshes skipped
 * because their bounds are outside the view. */
/* Cooked text's visible bounds [left, top, right, bottom], relative to its
 * anchor, before clipping. Returns zero for bitmap text or empty ink. */
int p2e_text_ink_bounds(const P2eWorld *world, const P2eText *text, float bounds[4]);
uint32_t p2e_world_draw(const P2eWorld *world, const P2eRenderer *renderer);
/* The environment of a scene, or the default (white ambient, no sun, no fog). */
const P2eEnvironment *p2e_scene_environment(const P2eSceneHeader *scene);

/* Distance along a unit `direction` to the nearest static or moving collider
 * within `reach`, or a negative value. `normal` may be NULL. */
float p2e_world_raycast(const P2eWorld *world, const float origin[3], const float direction[3], float reach, float normal[3]);
/* Pushes a sphere out of the colliders; returns nonzero if it touched any. */
int p2e_world_collide_sphere(const P2eWorld *world, float center[3], float radius);

#ifdef __cplusplus
}
#endif
#endif
