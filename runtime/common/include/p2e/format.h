/* Cooked data format, version 14. Shared contract: see docs/INTERFACE_CONTRACTS.md.
 * Little-endian. Offsets are bytes. Structs have no implicit padding. */
#ifndef P2E_FORMAT_H
#define P2E_FORMAT_H

#include <stddef.h>
#include <stdint.h>

#define P2E_FOURCC(a, b, c, d) ((uint32_t)(a) | ((uint32_t)(b) << 8) | ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))
#define P2E_PAK_MAGIC P2E_FOURCC('P', '2', 'P', 'K')
#define P2E_SCENE_MAGIC P2E_FOURCC('P', '2', 'S', 'C')
#define P2E_MESH_MAGIC P2E_FOURCC('P', '2', 'M', 'S')
#define P2E_TEXTURE_MAGIC P2E_FOURCC('P', '2', 'T', 'X')
#define P2E_TILEMAP_MAGIC P2E_FOURCC('P', '2', 'T', 'M')
#define P2E_SOUND_MAGIC P2E_FOURCC('P', '2', 'S', 'D')
#define P2E_COLLISION_MAGIC P2E_FOURCC('P', '2', 'C', 'L')
#define P2E_FONT_MAGIC P2E_FOURCC('P', '2', 'F', 'N')
#define P2E_SKIN_MAGIC P2E_FOURCC('P', '2', 'S', 'K')
#define P2E_FORMAT_VERSION 14u

/* Content requirements only. Save and MMCE are platform capabilities. */
#define P2E_MODULE_2D (1u << 0)
#define P2E_MODULE_3D (1u << 1)
#define P2E_MODULE_AUDIO (1u << 2)
#define P2E_MODULE_MUSIC_STREAM (1u << 3)
#define P2E_MODULE_SKINNING (1u << 6) /* 4 and 5 are save and MMCE: capabilities, not content */
#define P2E_MODULE_SECTORS (1u << 7)
#define P2E_MODULE_PARTICLES (1u << 8)
#define P2E_MODULE_VEHICLES (1u << 9)
#define P2E_MODULE_MASK (P2E_MODULE_2D | P2E_MODULE_3D | P2E_MODULE_AUDIO | P2E_MODULE_MUSIC_STREAM | P2E_MODULE_SKINNING | \
                         P2E_MODULE_SECTORS | P2E_MODULE_PARTICLES | P2E_MODULE_VEHICLES)

/* PS2 ELF section checked by CLI export, in uint32_t little-endian words:
 * magic, supported PAK version, supported content module bits. */
#define P2E_ELF_PAK_SECTION ".p2e_pak"
#define P2E_ELF_PAK_MAGIC P2E_FOURCC('P', '2', 'E', 'L')
#define P2E_ELF_PAK_SIZE 12u

#define P2E_ALIGN 16u               /* every blob and vertex stream */
#define P2E_NONE 0xFFFFFFFFu        /* "no texture", "no sound" */
#define P2E_MAX_ASSETS 1024u
#define P2E_MAX_ENTITIES 2048u      /* also bounds every scene section */
#define P2E_MAX_MESH_VERTICES 65535u
#define P2E_MAX_TEXTURE_SIZE 512u
#define P2E_MAX_BATCH_VERTICES 72u  /* one VU1 batch: 3 streams of 16 bytes per vertex */
#define P2E_MAX_TILEMAP_SIDE 256u
#define P2E_MAX_TILES 1023u         /* tile IDs in one tileset */
#define P2E_MAX_TILEMAPS 8u         /* per scene */
#define P2E_BITMAP_TEXT_CAPACITY 32u
#define P2E_TEXT_CAPACITY 128u       /* including the terminating NUL */
/* GS memory left for textures with 640x448 double CT32 + Z16S. */
#define P2E_GS_TEXTURE_BYTES (1296u * 1024u)
/* Largest GAME.PAK the PS2 runtime can hold. */
#define P2E_MAX_PAK_BYTES (9u * 1024u * 1024u)
/* SPU2 memory budget for all samples in a PAK (of 2 MiB; the rest is the driver's). */
#define P2E_SPU_SAMPLE_BYTES (1536u * 1024u)
/* Memory the PS2 runtime gives one scene's mutable state. */
#define P2E_ARENA_BYTES (512u * 1024u)
/* Static collision: triangles in the world, indexed by a grid over x and z. */
#define P2E_MAX_COLLISION_TRIANGLES 16384u
#define P2E_MAX_COLLISION_GRID 128u
#define P2E_MAX_COLLISION_INDICES 131072u
#define P2E_MAX_COLLIDERS 64u /* moving boxes per scene */
#define P2E_MAX_SCRIPTS 256u    /* scripted entities per scene */
#define P2E_MAX_ANIMATIONS 128u /* keyframe animations per scene */
#define P2E_MAX_KEYS 2048u      /* keyframes per scene */
#define P2E_TITLE_CAPACITY 32u  /* including the terminating NUL */
/* Skeletal animation (C15). */
#define P2E_MAX_JOINTS 32u            /* per skin */
#define P2E_MAX_SKIN_CLIPS 16u        /* per skin */
#define P2E_MAX_SKIN_FRAMES 1200u     /* per skin, all clips */
#define P2E_MAX_SKINNED 16u           /* skinned instances per scene */
#define P2E_MAX_SKINNED_VERTICES 12288u /* per scene, all instances */
#define P2E_SKIN_RATE 30.0f           /* sampled frames per second */
#define P2E_MAX_SKIN_SPEED 16.0f
/* Animation events and attachment sockets (C18). */
#define P2E_MAX_SKIN_EVENTS 8u /* per skinned instance */
#define P2E_MAX_SOCKETS 16u    /* attached entities per scene */
/* World sectors (C20). */
#define P2E_MAX_SECTORS 16u      /* per scene */
#define P2E_MAX_SECTOR_SLOTS 4u  /* resident sectors: 1 to this */
#define P2E_DEFAULT_SECTOR_SLOTS 2u
#define P2E_MAX_SECTOR_EXTENT 100000.0f /* of a half size or margin, metres */
/* Particles (C21). */
#define P2E_MAX_EMITTERS 16u             /* per scene */
#define P2E_MAX_EMITTER_PARTICLES 256u   /* per emitter */
#define P2E_MAX_PARTICLES 512u           /* per scene, the maxima added up */
#define P2E_MAX_PARTICLE_LIFE 36000u     /* steps of 1/60 s: ten minutes */
#define P2E_MAX_PARTICLE_RATE (200u << 16) /* births per step, 16.16: 12000 a second */
#define P2E_MAX_PARTICLE_VALUE 100000.0f /* of a speed, a size or a gravity */
/* Arcade vehicles and tracks (C22). */
#define P2E_MAX_VEHICLES 8u          /* per scene */
#define P2E_MAX_TRACK_POINTS 128u    /* per scene */
#define P2E_MAX_CHECKPOINTS 32u      /* per scene, of the track points */
#define P2E_MIN_TRACK_POINTS 3u      /* a lap needs a loop */
#define P2E_MIN_CHECKPOINTS 2u       /* with one, reversing over the line would count laps */
#define P2E_MAX_CHASE_CAMERAS 8u     /* per scene */
#define P2E_MAX_LAPS 99u
#define P2E_MAX_VEHICLE_SPEED 100.0f /* metres a second, forwards or back */
#define P2E_MIN_VEHICLE_RADIUS 0.1f
#define P2E_MAX_VEHICLE_RADIUS 10.0f
/* Surfaces whose normal has at least this y are walkable: the first-person
 * movement and the navigation grid share the limit (about 53 degrees). */
#define P2E_GROUND_NORMAL 0.6f

/* FNV-1a. Behaviour, tag and event names travel as this hash. */
static inline uint32_t p2e_hash(const char *name)
{
    uint32_t h = 2166136261u;
    while (*name) h = (h ^ (uint8_t)*name++) * 16777619u;
    return h;
}

typedef enum P2eAssetType {
    P2E_ASSET_SCENE = 1,
    P2E_ASSET_MESH = 2,
    P2E_ASSET_TEXTURE = 3,
    P2E_ASSET_TILEMAP = 4,
    P2E_ASSET_SOUND = 5,
    P2E_ASSET_COLLISION = 6,
    P2E_ASSET_FONT = 7,
    P2E_ASSET_DATA = 8,
    P2E_ASSET_SKIN = 9
} P2eAssetType;

/* The file has two parts. The resident part, [0, resident_size), holds the
 * header, the entry table, every scene and whatever more than one scene uses;
 * it stays in memory. Behind it come one group per scene, the assets only that
 * scene uses, loaded when the scene is entered (see p2e_pak_load_group), each
 * followed by the groups of that scene's sectors (P2eSector), loaded while the
 * game is in it, and then streamed sounds, which are never loaded whole. */
#define P2E_STREAM_ALIGN 2048u /* of resident_size, groups and streamed sounds */
#define P2E_MAX_FILE_BYTES (256u * 1024u * 1024u)
#define P2E_STREAM_SOUND_BYTES (256u * 1024u) /* music above this is streamed */

typedef struct P2ePakHeader {
    uint32_t magic, version, asset_count, total_size;
    uint32_t entry_offset, startup_scene; /* index into the entry table */
    uint32_t game_id;                     /* names the game's save data */
    uint32_t resident_size;
    char title[P2E_TITLE_CAPACITY];       /* NUL terminated */
    uint32_t required_modules, reserved;  /* P2E_MODULE_* bits, then zero */
    uint64_t content_hash;               /* FNV-1a-64 over total_size bytes with this field zero */
} P2ePakHeader;

/* A scene's `asset_id` is a stable hash of its project path: saves refer to it. */
typedef struct P2ePakEntry {
    uint64_t asset_id;
    uint32_t type, offset, size, reserved;
} P2ePakEntry;

/* Vertex streams are non-indexed triangle lists, counter-clockwise seen from the
 * front. Position (x,y,z,1), texcoord (u,v,1,0) and normal (x,y,z,0) are 16 bytes
 * per vertex. The optional colour stream is 4 bytes per vertex (255 is 1.0) and
 * holds baked lighting; `color_offset` 0 means white. `batch_bounds_offset` is one
 * bounding sphere (x,y,z,radius) per run of `batch_vertex_count` vertices, the
 * last run possibly shorter. `batch_vertex_count` is a multiple of 12, so every
 * batch of every stream starts on a quadword. All offsets are P2E_ALIGN aligned. */
typedef struct P2eMeshHeader {
    uint32_t magic, version, vertex_count, batch_vertex_count;
    uint32_t position_offset, uv_offset, normal_offset, color_offset;
    uint32_t batch_bounds_offset, reserved[3];
    float bounds_center[3], bounds_radius;
} P2eMeshHeader;

/* `cell_offset` is uint32[columns*rows+1], the start of each cell's run in the
 * uint16 index array at `index_offset`; cells are row major, rows along +z.
 * A triangle is nine floats: corners a, b, c. */
typedef struct P2eCollisionHeader {
    uint32_t magic, version, triangle_count, triangle_offset;
    uint32_t columns, rows;
    float origin[2]; /* world x and z of the grid's lowest corner */
    float cell_size;
    uint32_t cell_offset, index_offset, index_count;
} P2eCollisionHeader;

/* GS pixel storage modes. Alpha is GS-native: 128 is opaque. Rows run top to
 * bottom, not swizzled: the GS swizzles during a host-to-local transfer. */
#define P2E_PSMCT32 0x00u
#define P2E_PSMT8 0x13u /* one byte per pixel, indexing 256 CLUT entries */
#define P2E_PSMT4 0x14u /* two pixels per byte, the left one in the low nibble; 16 entries */
/* Smallest side of an indexed texture: GS transfer widths come in steps of 8. */
#define P2E_MIN_INDEXED_SIZE 8u
#define P2E_CLUT_ENTRIES(psm) ((psm) == P2E_PSMT8 ? 256u : (psm) == P2E_PSMT4 ? 16u : 0u)

typedef struct P2eTextureHeader {
    uint32_t magic, version, width, height; /* powers of two */
    uint32_t psm, pixel_offset, pixel_size;
    uint32_t clut_offset; /* indexed: RGBA8 entries in index order (not CSM1); else 0 */
} P2eTextureHeader;

/* GS memory accounting, shared by the cooker, the editor and the runtime. A
 * texture takes whole 8 KiB pages (CT32 64x32, T8 128x64, T4 128x128). CLUTs
 * are CT32 and packed into pages of their own, in 256-byte blocks: 4 for a
 * 256-entry CLUT, 1 for a 16-entry one. */
#define P2E_PAGE_BYTES 8192u
#define P2E_TEXTURE_PAGE_WIDTH(psm) ((psm) == P2E_PSMCT32 ? 64u : 128u)
#define P2E_TEXTURE_PAGE_HEIGHT(psm) ((psm) == P2E_PSMCT32 ? 32u : (psm) == P2E_PSMT8 ? 64u : 128u)
#define P2E_TEXTURE_PAGES(psm, w, h) \
    ((((w) + P2E_TEXTURE_PAGE_WIDTH(psm) - 1u) / P2E_TEXTURE_PAGE_WIDTH(psm)) * \
     (((h) + P2E_TEXTURE_PAGE_HEIGHT(psm) - 1u) / P2E_TEXTURE_PAGE_HEIGHT(psm)))
#define P2E_CLUT_BLOCKS(psm) ((psm) == P2E_PSMT8 ? 4u : (psm) == P2E_PSMT4 ? 1u : 0u)
/* Bytes of the pages holding `blocks` CLUT blocks in total. */
#define P2E_CLUT_BYTES(blocks) ((((blocks) + 31u) / 32u) * P2E_PAGE_BYTES)

/* A grid of tile IDs: 0 is empty, n is tile n-1 of a tileset that is `columns`
 * by `rows` tiles, counted left to right, top to bottom. */
#define P2E_TILE_SOLID 1u    /* blocks from every side */
#define P2E_TILE_PLATFORM 2u /* blocks only a body falling onto its top edge */
#define P2E_TILE_HAZARD 4u   /* touching it sends the player back to the start */

typedef struct P2eTilemapHeader {
    uint32_t magic, version;
    uint32_t width, height;           /* cells */
    uint32_t tile_width, tile_height; /* canvas pixels, 8..128 */
    uint32_t columns, rows;           /* tileset grid */
    uint32_t tile_count;              /* highest tile ID in use, <= columns*rows */
    uint32_t cell_offset;             /* uint16[width*height], row major */
    uint32_t flag_offset;             /* uint8[tile_count], P2E_TILE_* per tile */
    uint32_t reserved;
} P2eTilemapHeader;

/* Mono SPU2 ADPCM, 16-byte blocks of 28 samples, ready to upload. When `loop`
 * is set the block flags already loop the whole sample. */
typedef struct P2eSoundHeader {
    uint32_t magic, version, sample_rate, loop;
    uint32_t data_offset, data_size;
    /* 0: the samples are at data_offset in this entry, and are loaded into SPU2
     * memory. Otherwise they are at this offset in the file (data_offset is 0)
     * and the platform streams them; only scene music is cooked this way. */
    uint32_t stream_offset;
    uint32_t reserved;
} P2eSoundHeader;

/* A skinned mesh's skeleton, weights and clips. It goes with the mesh it was
 * cooked from: `vertex_count` entries of P2eSkinVertex follow that mesh's
 * vertex stream. Joints have their parents before them. Every offset is
 * P2E_ALIGN aligned. Frame f of joint j is at (f * joint_count + j): four
 * int16 of a unit quaternion (32767 is 1.0) and three floats of translation,
 * relative to the parent joint, or to the model for a root. A clip's frames
 * are 1/P2E_SKIN_RATE apart and start at `first_frame`; clips follow each
 * other in order. The sphere holds the mesh in the bind pose and in every
 * sampled frame, with a margin for blends. */
typedef struct P2eSkinHeader {
    uint32_t magic, version, joint_count, vertex_count;
    uint32_t clip_count, frame_count; /* frames of all clips together */
    uint32_t joint_offset, vertex_offset, clip_offset, rotation_offset, translation_offset, reserved;
    float center[3], radius;
} P2eSkinHeader;

/* The inverse bind matrix is 3x4, column major: the fourth row is 0 0 0 1. */
typedef struct P2eSkinJoint {
    float inverse_bind[12];
    int32_t parent; /* -1, or an index lower than this joint's */
    uint32_t reserved[3];
} P2eSkinJoint;

/* The weights sum to 255. */
typedef struct P2eSkinVertex {
    uint8_t joint[2], weight[2];
} P2eSkinVertex;

typedef struct P2eSkinClip {
    uint32_t name; /* p2e_hash, unique in the skin */
    uint32_t frame_count, first_frame, reserved;
} P2eSkinClip;

#define P2E_SKIN_AUTOPLAY 1u
#define P2E_SKIN_LOOP 2u
/* The root joint's horizontal translation stays at the clip's first frame in
 * the pose, and scripts get its movement instead (C18). The root is joint 0. */
#define P2E_SKIN_ROOT_MOTION 4u

/* One skinned entity. It has a mesh instance whose mesh the skin belongs to,
 * without levels of detail. A skin without clips holds its bind pose. */
typedef struct P2eSkinInstance {
    uint32_t entity, skin; /* skin is an entry index */
    uint32_t clip;         /* the first one played */
    uint32_t flags;        /* P2E_SKIN_* */
    float speed;           /* 0..P2E_MAX_SKIN_SPEED */
    /* [first_event, first_event + event_count) of P2E_SEC_SKIN_EVENT. The
     * instances' runs cover that section in order. */
    uint32_t first_event, event_count;
} P2eSkinInstance;

/* An event of one skinned instance: the entity's script gets `name` when the
 * playing `clip` passes `time` seconds. A run is sorted by clip, then time. */
typedef struct P2eSkinEvent {
    uint32_t clip;
    float time; /* 0 to the clip's length */
    uint32_t name; /* p2e_hash */
} P2eSkinEvent;

/* An entity attached to a joint of its parent's skin: its world transform is
 * the parent's, times the joint's pose in model space (rotation and translation,
 * without scale), times its own local transform. Records are sorted by entity. */
typedef struct P2eSocket {
    uint32_t entity, joint;
} P2eSocket;

/* Scene sections: arrays of the records below, located by byte offset from the
 * start of the scene blob. */
enum {
    P2E_SEC_ENTITY,
    P2E_SEC_CAMERA,
    P2E_SEC_MESH,
    P2E_SEC_SPRITE,
    P2E_SEC_SPIN,
    P2E_SEC_TILEMAP,
    P2E_SEC_ANIMATOR,
    P2E_SEC_PLAYER, /* at most one */
    P2E_SEC_TRIGGER,
    P2E_SEC_MOVER,
    P2E_SEC_TEXT,
    P2E_SEC_DRAW,   /* uint32_t P2E_DRAW_ITEM values, back to front */
    P2E_SEC_ENVIRONMENT, /* at most one */
    P2E_SEC_FPS_PLAYER,  /* at most one, and not together with P2E_SEC_PLAYER */
    P2E_SEC_COLLIDER,
    P2E_SEC_SCRIPT,
    P2E_SEC_TAG,
    P2E_SEC_ANIMATION,
    P2E_SEC_KEY,
    P2E_SEC_LOD,     /* P2eLod, referenced by mesh instances */
    P2E_SEC_CLUSTER, /* P2eCluster: runs of the mesh section that lie near each other */
    P2E_SEC_ENTITY_ID,    /* uint64_t per dense entity, unique and nonzero within the scene */
    P2E_SEC_ENTITY_ORDER, /* uint16_t dense indices in strictly increasing ID order */
    P2E_SEC_NAV,          /* at most one P2eNavGrid, its cells behind it; first-person scenes only */
    P2E_SEC_SKIN,         /* P2eSkinInstance, one per skinned entity */
    P2E_SEC_SKIN_EVENT,   /* P2eSkinEvent, in the order of the instances */
    P2E_SEC_SOCKET,       /* P2eSocket, by ascending entity */
    P2E_SEC_SECTOR,       /* P2eSector, at most P2E_MAX_SECTORS; 3D scenes only */
    P2E_SEC_EMITTER,      /* P2eEmitter, by ascending entity */
    P2E_SEC_SKY,          /* at most one P2eSky; 3D only */
    P2E_SEC_VEHICLE,      /* P2eVehicle, by ascending entity */
    P2E_SEC_TRACK_POINT,  /* P2eTrackPoint, in the order of the lap; a record's index is its number */
    P2E_SEC_CHASE_CAMERA, /* P2eChaseCamera, by ascending camera entity */
    P2E_SEC_COUNT
};

#define P2E_EMITTER_ADDITIVE 1u /* otherwise source over */
#define P2E_EMITTER_EMITTING 2u /* emits from the start, its burst first */
#define P2E_EMITTER_CANVAS 4u   /* a 2D entity's: particles are canvas pixels, +y down */

/* A particle emitter (C21): squares that face the camera, born at the entity
 * within `spread` radians of its up direction. Its particles keep their own
 * positions once born. Times are steps of 1/60 s and the rate is births per
 * step in 16.16 fixed point, so that births and deaths are counted alike on
 * every machine. Lengths are metres, or canvas pixels with P2E_EMITTER_CANVAS;
 * `gravity` pulls down (towards -y in the world, +y on the canvas). Size and
 * colour go from the value at birth, [0], to the value at death, [1]. */
typedef struct P2eEmitter {
    uint32_t entity, texture, flags; /* texture: a scene entry, or P2E_NONE for white */
    uint32_t seed;                   /* of its generator; not 0 */
    uint16_t max, burst;             /* 1..P2E_MAX_EMITTER_PARTICLES; burst at most max */
    uint32_t rate;
    uint16_t life, life_vary;        /* at least 1; a particle lives life +/- life_vary */
    float speed, speed_vary;         /* units a second */
    float spread;                    /* radians from up, 0..pi */
    float gravity;                   /* units a second squared */
    float size[2];                   /* the side of the square */
    uint8_t color[2][4];             /* 255 is 1.0 */
} P2eEmitter;

/* The panorama around the camera (C21): a sphere drawn before everything else,
 * without light or fog and writing no depth. `mesh` is that sphere, of radius 1
 * and textured so that the image's width goes once around and its height from
 * straight up to straight down, the image's middle towards -z. */
typedef struct P2eSky {
    uint32_t mesh, texture; /* scene entries */
    uint8_t color[4];       /* tint; alpha is not used */
} P2eSky;

/* A part of a 3D scene whose meshes and textures are in memory only near the
 * camera (C20). The entity and everything below it is its content; sectors do
 * not nest. The box is world aligned, `half` metres around the entity, and the
 * sector stays wanted until the camera leaves the box grown by `margin`.
 * Meshes and textures that only this sector uses are its group: a part of the
 * file behind its scene's group, P2E_STREAM_ALIGN aligned, loaded on its own.
 * `texture_pages` and `clut_blocks` are what that group's textures take of GS
 * memory, so room for the largest sector can be set aside before any loads. */
typedef struct P2eSector {
    uint32_t entity;
    float half[3];
    float margin;
    uint32_t group_offset, group_size; /* 0, 0: the sector has no data of its own */
    uint16_t texture_pages, clut_blocks;
} P2eSector;

/* Who drives a vehicle (C22). */
#define P2E_DRIVER_PAD 0u      /* the player's controller; at most one a scene */
#define P2E_DRIVER_COMPUTER 1u /* follows the track points */
#define P2E_DRIVER_SCRIPT 2u   /* p2e_vehicle_drive */

/* An arcade vehicle (C22): the entity, whose meshes and children are the body,
 * moves as one sphere. Forward is the entity's -Z. Metres, seconds, radians;
 * the grips are the share of the sideways speed that dies in a second. The
 * entity is `ride_height` above the ground it stands on. */
typedef struct P2eVehicle {
    uint32_t entity, driver; /* P2E_DRIVER_* */
    float top_speed, reverse_speed;
    float acceleration, braking, drag;
    float steer_rate;     /* of the heading, radians a second */
    float steer_at_speed; /* 0..1: how much of it is left at top speed */
    float grip, handbrake_grip;
    float radius, ride_height;
    float skill; /* of the computer driver: scales its speed, 0.1..1 */
} P2eVehicle;

#define P2E_TRACK_CHECKPOINT 1u

/* A point of the lap. Point 0 is the start and finish line and a checkpoint.
 * A checkpoint is a gate `half_width` to each side, across the direction from
 * the point before to the point after. */
typedef struct P2eTrackPoint {
    uint32_t entity;
    float half_width;
    uint32_t flags; /* P2E_TRACK_* */
} P2eTrackPoint;

/* A camera that follows an entity from behind (C22). */
typedef struct P2eChaseCamera {
    uint32_t entity, target; /* the camera's entity and the followed one */
    float distance, height;  /* behind and above the target */
    float stiffness;         /* a second: how fast it closes on that place */
} P2eChaseCamera;

typedef struct P2eSection {
    uint32_t count, offset;
} P2eSection;

#define P2E_DRAW_SPRITE 0u
#define P2E_DRAW_TILEMAP 1u
#define P2E_DRAW_TEXT 2u
#define P2E_DRAW_ITEM(kind, index) (((uint32_t)(kind) << 24) | (uint32_t)(index))
#define P2E_DRAW_KIND(item) ((item) >> 24)
#define P2E_DRAW_INDEX(item) ((item) & 0xFFFFFFu)

typedef struct P2eSceneHeader {
    uint32_t magic, version;
    uint8_t clear_color[4];
    int32_t camera_follow;  /* entity the 2D camera follows, or -1 */
    float camera_bounds[4]; /* min x, min y, max x, max y in canvas pixels; empty = unbounded */
    uint32_t music;         /* looping sound entry, or P2E_NONE */
    uint32_t collision;     /* collision entry, or P2E_NONE */
    P2eSection section[P2E_SEC_COUNT];
    float fade_seconds;     /* fade from black on entering, to black on leaving; 0 = cut */
    uint32_t sector_slots;  /* resident sectors, 1..P2E_MAX_SECTOR_SLOTS; 0 without sectors */
    uint32_t group_offset, group_size; /* this scene's part of the file; 0, 0 if none */
    uint32_t laps; /* of a race, 1..P2E_MAX_LAPS; 0 in a scene without track points */
} P2eSceneHeader;

#define P2E_ENTITY_ENABLED 1u
#define P2E_ENTITY_SAVED 2u
#define P2E_ENTITY_STATE_SHIFT 8u
#define P2E_ENTITY_STATE_MAX 0xFFFFFFu

/* 2D entities use canvas pixels in position x/y (+y down) and rotate about z,
 * which reads clockwise on screen. */
typedef struct P2eEntity {
    float position[3];
    uint32_t flags;
    float rotation[4]; /* unit quaternion x,y,z,w */
    float scale[3];
    int32_t parent;    /* -1, or an index lower than this entity's */
} P2eEntity;

typedef struct P2eCamera {
    uint32_t entity;
    float fov_y, near_z, far_z; /* fov in radians */
} P2eCamera;

/* Material flags of a mesh instance. */
#define P2E_MAT_LIT 1u          /* ambient and sun from the environment, per vertex */
#define P2E_MAT_ALPHA_TEST 2u   /* discard texels less than half opaque */
#define P2E_MAT_BLEND 4u        /* source over, no depth write, drawn after opaque */
#define P2E_MAT_ADDITIVE 8u     /* source added, no depth write, drawn after opaque */
#define P2E_MAT_DOUBLE_SIDED 16u /* otherwise back faces are not drawn */
#define P2E_MAT_NO_FOG 32u
#define P2E_MAT_SKY 64u /* of a draw, never cooked: no depth write, image clamped top and bottom */

typedef struct P2eMeshInstance {
    uint32_t entity, mesh, texture; /* mesh/texture are entry table indices */
    uint8_t color[4];               /* 255 is 1.0 */
    uint32_t flags;                 /* P2E_MAT_* */
    uint32_t lod;                   /* index into P2E_SEC_LOD, or P2E_NONE */
} P2eMeshInstance;

#define P2E_LOD_LEVELS 2u

/* Coarser meshes by distance from the camera: from distance[i] on, mesh[i]
 * is drawn instead (i ascending; P2E_NONE ends the list). Beyond cull_distance,
 * if it is not zero, nothing is drawn. */
typedef struct P2eLod {
    uint32_t mesh[P2E_LOD_LEVELS];
    float distance[P2E_LOD_LEVELS];
    float cull_distance;
} P2eLod;

/* Instances [first, first + count) of the mesh section, close together when
 * cooked: the runtime culls them as one. Clusters cover the section in order. */
typedef struct P2eCluster {
    uint32_t first, count;
} P2eCluster;

#define P2E_MAX_CLUSTERS 256u

/* Vertex colour = colour stream * instance colour, and for P2E_MAT_LIT also
 * * (ambient + sun_color * max(0, dot(world normal, sun_direction))), clamped.
 * Fog is linear in view depth d: f = clamp((fog_end - d) / (fog_end - fog_start)),
 * result = fog_color + (colour - fog_color) * f. fog_end <= fog_start is no fog.
 * Additive meshes use black as their fog colour, so distance fades them out. */
typedef struct P2eEnvironment {
    float ambient[3];
    float sun_direction[3]; /* unit vector towards the light */
    float sun_color[3];
    float fog_start, fog_end;
    uint8_t fog_color[4];
} P2eEnvironment;

#define P2E_SCREEN_SPACE 1u /* ignores the 2D camera: HUD */

/* Centred on the entity; the entity transform scales and rotates it. */
typedef struct P2eSprite {
    uint32_t entity, texture;
    float size[2];
    float uv[4];       /* u0,v0,u1,v1; replaced by the animator if there is one */
    uint8_t color[4];
    uint32_t flags;
    uint32_t animator; /* index into the animator section, or P2E_NONE */
} P2eSprite;

typedef struct P2eSpin {
    uint32_t entity;
    float radians_per_second[3];
} P2eSpin;

/* The map's top-left corner is the entity position; its rotation and scale are ignored. */
typedef struct P2eTilemap {
    uint32_t entity, tilemap, texture;
    uint8_t color[4];
} P2eTilemap;

enum { P2E_CLIP_IDLE, P2E_CLIP_RUN, P2E_CLIP_JUMP, P2E_CLIP_FALL, P2E_CLIP_COUNT };

/* Frames are cells of a `columns` by `rows` sheet. The player picks a clip from
 * its movement; everything else plays clip 0. An empty clip falls back to clip 0. */
typedef struct P2eAnimator {
    uint16_t columns, rows;
    uint16_t first[P2E_CLIP_COUNT], count[P2E_CLIP_COUNT];
    float fps;
    uint32_t reserved;
} P2eAnimator;

#define P2E_PLAYER_TOPDOWN 1u /* four-way movement, no gravity or jumping */

typedef struct P2ePlayer {
    uint32_t entity, flags;
    float half_width, half_height;   /* collision box around the entity position */
    float move_speed, jump_speed;    /* canvas pixels per second */
    float gravity, max_fall;         /* pixels per second squared / per second */
    uint32_t jump_sound, hurt_sound; /* entry index or P2E_NONE */
} P2ePlayer;

/* SCRIPT has no built-in effect: it only reports contact to the entity's script. */
enum { P2E_TRIGGER_COLLECT = 1, P2E_TRIGGER_HAZARD = 2, P2E_TRIGGER_GOAL = 3, P2E_TRIGGER_SWITCH = 4, P2E_TRIGGER_SCRIPT = 5 };

#define P2E_TRIGGER_USE 1u       /* fires only when the player presses square inside it */
#define P2E_TRIGGER_NEEDS_ALL 2u /* ignored until every collectible is taken */

/* A box around the entity position; 2D scenes ignore the z half extent. */
typedef struct P2eTrigger {
    uint32_t entity, kind, flags;
    float half[3];
    /* GOAL: scene entry, or P2E_NONE to restart this one. SWITCH: the entity whose
     * triggered movers start. Otherwise P2E_NONE. */
    uint32_t target;
    uint32_t sound; /* entry index or P2E_NONE */
} P2eTrigger;

#define P2E_MOVER_TRIGGERED 1u

/* Moves the entity to start+offset and back, `period` seconds for the round trip.
 * With P2E_MOVER_TRIGGERED it waits for a switch, then moves once to start+offset
 * in `period` seconds and stays. */
typedef struct P2eMover {
    uint32_t entity;
    float offset[3];
    float period;
    uint32_t flags;
} P2eMover;

/* First-person character. The entity position is the eye; the body is an upright
 * capsule whose feet are `eye_height` below it. World units and seconds. */
typedef struct P2eFpsPlayer {
    uint32_t entity;
    float radius, height, eye_height, step_height;
    float move_speed, turn_speed; /* units per second, radians per second */
    float jump_speed, gravity, max_fall;
    uint32_t jump_sound, hurt_sound; /* entry index or P2E_NONE */
} P2eFpsPlayer;

/* A box that moves with its entity and blocks the first-person character: the
 * world axis-aligned box around `center` +- `half` in the entity's space. */
typedef struct P2eCollider {
    uint32_t entity;
    float center[3], half[3];
} P2eCollider;

/* What `P2eScriptInstance.ref` points at. */
enum { P2E_REF_NONE, P2E_REF_ENTITY, P2E_REF_SCENE, P2E_REF_SOUND };

/* Attaches the behaviour whose name hashes to `behaviour` to an entity. `ref`
 * is an entity index or an entry index, by `ref_kind`, else P2E_NONE. */
typedef struct P2eScriptInstance {
    uint32_t entity, behaviour, ref, ref_kind;
    float param[4];
} P2eScriptInstance;

typedef struct P2eTag {
    uint32_t entity, tag; /* p2e_hash of the tag name */
} P2eTag;

#define P2E_ANIMATION_LOOP 1u
#define P2E_ANIMATION_AUTOPLAY 2u

/* Keys [first_key, first_key + key_count) of P2E_SEC_KEY, times ascending from
 * 0. Each is relative to the authored transform: offset is added, rotation is
 * applied after it, scale multiplies it. */
typedef struct P2eAnimation {
    uint32_t entity, first_key, key_count, flags;
} P2eAnimation;

typedef struct P2eKey {
    float time; /* seconds */
    float offset[3];
    float rotation[4]; /* unit quaternion */
    float scale[3];
} P2eKey;

/* The navigation grid of a first-person scene. `width` x `height` cells of
 * `cell_size`, row major with rows along +z, the lowest corner at world x/z
 * `origin`. The header is followed by int16_t[width*height], the floor height
 * of each cell in centimetres or P2E_NAV_BLOCKED, then uint8_t[width*height],
 * bit d set if a walker can go straight to the neighbour P2E_NAV_STEP[d]. */
#define P2E_NAV_MAX_SIDE 128u
#define P2E_NAV_MIN_CELL 0.5f
#define P2E_NAV_MAX_CELL 4.0f
#define P2E_NAV_BLOCKED (-32768)
/* {dx, dz} of the eight neighbour bits, straight ones even. */
#define P2E_NAV_STEP {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}}

typedef struct P2eNavGrid {
    float origin[2], cell_size;
    uint16_t width, height;
} P2eNavGrid;

#define P2E_MAX_GLYPHS 512u
#define P2E_MAX_ATLAS_SIDE 256u
#define P2E_TEXT_FONT 2u
#define P2E_TEXT_MULTILINE 4u

typedef struct P2eFontHeader {
    uint32_t magic, glyph_count, atlas;
    uint16_t line_height, reserved;
} P2eFontHeader;

typedef struct P2eGlyph {
    uint32_t codepoint;
    uint16_t x, y;
    uint8_t width, height;
    int8_t offset_x, offset_y;
    uint8_t advance, reserved[3];
} P2eGlyph;

/* Legacy fixed-width bitmap text. The font texture holds ASCII 32..95 as 16 columns by
 * 4 rows; lower case is drawn as upper case. "{c}" expands to the number of
 * collectibles taken, "{t}" to the number in the scene and "{vN}" to game
 * variable N. */
typedef struct P2eText {
    uint32_t entity, texture, flags;
    float glyph_size; /* canvas pixels per line for a cooked font, square cell for legacy */
    uint8_t color[4];
    char text[P2E_TEXT_CAPACITY];
    float wrap_width;
    uint8_t alignment, reserved[3];
} P2eText;

#define P2E_STATIC_ASSERT(name, cond) typedef char p2e_assert_##name[(cond) ? 1 : -1]
P2E_STATIC_ASSERT(pak_header, sizeof(P2ePakHeader) == 80);
P2E_STATIC_ASSERT(pak_version, offsetof(P2ePakHeader, version) == 4);
P2E_STATIC_ASSERT(pak_asset_count, offsetof(P2ePakHeader, asset_count) == 8);
P2E_STATIC_ASSERT(pak_total_size, offsetof(P2ePakHeader, total_size) == 12);
P2E_STATIC_ASSERT(pak_entry_offset, offsetof(P2ePakHeader, entry_offset) == 16);
P2E_STATIC_ASSERT(pak_startup_scene, offsetof(P2ePakHeader, startup_scene) == 20);
P2E_STATIC_ASSERT(pak_game_id, offsetof(P2ePakHeader, game_id) == 24);
P2E_STATIC_ASSERT(pak_resident_size, offsetof(P2ePakHeader, resident_size) == 28);
P2E_STATIC_ASSERT(pak_title, offsetof(P2ePakHeader, title) == 32);
P2E_STATIC_ASSERT(pak_modules, offsetof(P2ePakHeader, required_modules) == 64);
P2E_STATIC_ASSERT(pak_reserved, offsetof(P2ePakHeader, reserved) == 68);
P2E_STATIC_ASSERT(pak_hash, offsetof(P2ePakHeader, content_hash) == 72);
P2E_STATIC_ASSERT(pak_entry, sizeof(P2ePakEntry) == 24);
P2E_STATIC_ASSERT(mesh_header, sizeof(P2eMeshHeader) == 64);
P2E_STATIC_ASSERT(texture_header, sizeof(P2eTextureHeader) == 32);
P2E_STATIC_ASSERT(tilemap_header, sizeof(P2eTilemapHeader) == 48);
P2E_STATIC_ASSERT(sound_header, sizeof(P2eSoundHeader) == 32);
P2E_STATIC_ASSERT(scene_header, sizeof(P2eSceneHeader) == 324);
P2E_STATIC_ASSERT(scene_sections, offsetof(P2eSceneHeader, section) == 40 && sizeof(P2eSection) == 8);
P2E_STATIC_ASSERT(scene_identity, P2E_SEC_ENTITY_ID == 21 && P2E_SEC_ENTITY_ORDER == 22 && P2E_MAX_ENTITIES <= 65536u);
P2E_STATIC_ASSERT(nav_grid, sizeof(P2eNavGrid) == 16 && P2E_SEC_NAV == 23);
P2E_STATIC_ASSERT(scene_fade, offsetof(P2eSceneHeader, fade_seconds) == 304);
P2E_STATIC_ASSERT(scene_group_offset, offsetof(P2eSceneHeader, group_offset) == 312);
P2E_STATIC_ASSERT(scene_group_size, offsetof(P2eSceneHeader, group_size) == 316);
P2E_STATIC_ASSERT(scene_laps, offsetof(P2eSceneHeader, laps) == 320);
P2E_STATIC_ASSERT(entity, sizeof(P2eEntity) == 48);
P2E_STATIC_ASSERT(camera, sizeof(P2eCamera) == 16);
P2E_STATIC_ASSERT(mesh_instance, sizeof(P2eMeshInstance) == 24);
P2E_STATIC_ASSERT(lod, sizeof(P2eLod) == 20);
P2E_STATIC_ASSERT(cluster, sizeof(P2eCluster) == 8);
P2E_STATIC_ASSERT(sprite, sizeof(P2eSprite) == 44);
P2E_STATIC_ASSERT(spin, sizeof(P2eSpin) == 16);
P2E_STATIC_ASSERT(tilemap, sizeof(P2eTilemap) == 16);
P2E_STATIC_ASSERT(animator, sizeof(P2eAnimator) == 28);
P2E_STATIC_ASSERT(player, sizeof(P2ePlayer) == 40);
P2E_STATIC_ASSERT(trigger, sizeof(P2eTrigger) == 32);
P2E_STATIC_ASSERT(mover, sizeof(P2eMover) == 24);
P2E_STATIC_ASSERT(font_header, sizeof(P2eFontHeader) == 16);
P2E_STATIC_ASSERT(glyph, sizeof(P2eGlyph) == 16);
P2E_STATIC_ASSERT(text, sizeof(P2eText) == 156);
P2E_STATIC_ASSERT(collision_header, sizeof(P2eCollisionHeader) == 48);
P2E_STATIC_ASSERT(environment, sizeof(P2eEnvironment) == 48);
P2E_STATIC_ASSERT(fps_player, sizeof(P2eFpsPlayer) == 48);
P2E_STATIC_ASSERT(collider, sizeof(P2eCollider) == 28);
P2E_STATIC_ASSERT(script, sizeof(P2eScriptInstance) == 32);
P2E_STATIC_ASSERT(tag, sizeof(P2eTag) == 8);
P2E_STATIC_ASSERT(animation, sizeof(P2eAnimation) == 16);
P2E_STATIC_ASSERT(key, sizeof(P2eKey) == 44);
P2E_STATIC_ASSERT(skin_header, sizeof(P2eSkinHeader) == 64 && P2E_SEC_SKIN == 24 && P2E_ASSET_SKIN == 9);
P2E_STATIC_ASSERT(skin_joint, sizeof(P2eSkinJoint) == 64);
P2E_STATIC_ASSERT(skin_vertex, sizeof(P2eSkinVertex) == 4);
P2E_STATIC_ASSERT(skin_clip, sizeof(P2eSkinClip) == 16);
P2E_STATIC_ASSERT(skin_instance, sizeof(P2eSkinInstance) == 28);
P2E_STATIC_ASSERT(skin_event, sizeof(P2eSkinEvent) == 12 && P2E_SEC_SKIN_EVENT == 25);
P2E_STATIC_ASSERT(socket_record, sizeof(P2eSocket) == 8 && P2E_SEC_SOCKET == 26);
P2E_STATIC_ASSERT(sector_record, sizeof(P2eSector) == 32 && P2E_SEC_SECTOR == 27);
P2E_STATIC_ASSERT(emitter_record, sizeof(P2eEmitter) == 60 && P2E_SEC_EMITTER == 28);
P2E_STATIC_ASSERT(sky_record, sizeof(P2eSky) == 12 && P2E_SEC_SKY == 29);
P2E_STATIC_ASSERT(vehicle_record, sizeof(P2eVehicle) == 56 && P2E_SEC_VEHICLE == 30);
P2E_STATIC_ASSERT(track_record, sizeof(P2eTrackPoint) == 12 && P2E_SEC_TRACK_POINT == 31);
P2E_STATIC_ASSERT(chase_record, sizeof(P2eChaseCamera) == 20 && P2E_SEC_CHASE_CAMERA == 32);

#endif
