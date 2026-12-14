/* Cooked data format, version 1. Shared contract: see docs/INTERFACE_CONTRACTS.md.
 * Little-endian. Offsets are bytes. Structs have no implicit padding. */
#ifndef P2E_FORMAT_H
#define P2E_FORMAT_H

#include <stdint.h>

#define P2E_FOURCC(a, b, c, d) ((uint32_t)(a) | ((uint32_t)(b) << 8) | ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))
#define P2E_PAK_MAGIC P2E_FOURCC('P', '2', 'P', 'K')
#define P2E_SCENE_MAGIC P2E_FOURCC('P', '2', 'S', 'C')
#define P2E_MESH_MAGIC P2E_FOURCC('P', '2', 'M', 'S')
#define P2E_TEXTURE_MAGIC P2E_FOURCC('P', '2', 'T', 'X')
#define P2E_FORMAT_VERSION 1u

#define P2E_ALIGN 16u               /* every blob and vertex stream */
#define P2E_NONE 0xFFFFFFFFu        /* "no texture", "no camera" */
#define P2E_MAX_ASSETS 1024u
#define P2E_MAX_ENTITIES 2048u
#define P2E_MAX_MESH_VERTICES 65535u
#define P2E_MAX_TEXTURE_SIZE 512u
#define P2E_MAX_BATCH_VERTICES 72u  /* one VU1 batch: 3 streams of 16 bytes per vertex */
/* GS memory left for textures with 640x448 double CT32 + Z16S. */
#define P2E_GS_TEXTURE_BYTES (1296u * 1024u)
/* GS memory one PSMCT32 texture occupies: whole 64x32 pages of 8 KiB. */
#define P2E_CT32_TEXTURE_BYTES(w, h) ((((w) + 63u) / 64u) * (((h) + 31u) / 32u) * 8192u)
/* Largest GAME.PAK the PS2 runtime can hold. */
#define P2E_MAX_PAK_BYTES (9u * 1024u * 1024u)

typedef enum P2eAssetType { P2E_ASSET_SCENE = 1, P2E_ASSET_MESH = 2, P2E_ASSET_TEXTURE = 3 } P2eAssetType;

typedef struct P2ePakHeader {
    uint32_t magic, version, asset_count, total_size;
    uint32_t entry_offset, startup_scene; /* index into the entry table */
    uint32_t reserved[2];
} P2ePakHeader;

typedef struct P2ePakEntry {
    uint64_t asset_id;
    uint32_t type, offset, size, reserved;
} P2ePakEntry;

/* Vertex streams are non-indexed triangle lists, 16 bytes per vertex:
 * position (x,y,z,1), texcoord (u,v,1,0), normal (x,y,z,0): 48 bytes per vertex
 * across three separate arrays. Unlit renderers may skip the normals. */
typedef struct P2eMeshHeader {
    uint32_t magic, version, vertex_count, batch_vertex_count;
    uint32_t position_offset, uv_offset, normal_offset, reserved;
    float bounds_center[3], bounds_radius;
} P2eMeshHeader;

/* GS pixel storage mode values. Version 1 supports PSMCT32 only.
 * Alpha is GS-native: 128 is opaque. Rows run top to bottom, not swizzled. */
#define P2E_PSMCT32 0x00u

typedef struct P2eTextureHeader {
    uint32_t magic, version, width, height; /* powers of two */
    uint32_t psm, pixel_offset, pixel_size, reserved;
} P2eTextureHeader;

typedef struct P2eSceneHeader {
    uint32_t magic, version;
    uint32_t entity_count, camera_count, mesh_count, sprite_count, spin_count;
    uint32_t entity_offset, camera_offset, mesh_offset, sprite_offset, spin_offset;
    uint8_t clear_color[4];
    uint32_t reserved[3];
} P2eSceneHeader;

#define P2E_ENTITY_ENABLED 1u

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

typedef struct P2eMeshInstance {
    uint32_t entity, mesh, texture; /* mesh/texture are entry table indices */
    uint8_t color[4];               /* 255 is 1.0 */
} P2eMeshInstance;

/* Screen space: pixels of a 640x448 design canvas, origin top-left, +y down.
 * Sprites are stored already sorted back to front. */
typedef struct P2eSprite {
    uint32_t entity, texture;
    float center[2], size[2];
    float rotation;    /* radians, clockwise on screen */
    float uv[4];       /* u0,v0,u1,v1, normalised */
    uint8_t color[4];
} P2eSprite;

typedef struct P2eSpin {
    uint32_t entity;
    float radians_per_second[3];
} P2eSpin;

#define P2E_STATIC_ASSERT(name, cond) typedef char p2e_assert_##name[(cond) ? 1 : -1]
P2E_STATIC_ASSERT(pak_header, sizeof(P2ePakHeader) == 32);
P2E_STATIC_ASSERT(pak_entry, sizeof(P2ePakEntry) == 24);
P2E_STATIC_ASSERT(mesh_header, sizeof(P2eMeshHeader) == 48);
P2E_STATIC_ASSERT(texture_header, sizeof(P2eTextureHeader) == 32);
P2E_STATIC_ASSERT(scene_header, sizeof(P2eSceneHeader) == 64);
P2E_STATIC_ASSERT(entity, sizeof(P2eEntity) == 48);
P2E_STATIC_ASSERT(camera, sizeof(P2eCamera) == 16);
P2E_STATIC_ASSERT(mesh_instance, sizeof(P2eMeshInstance) == 16);
P2E_STATIC_ASSERT(sprite, sizeof(P2eSprite) == 48);
P2E_STATIC_ASSERT(spin, sizeof(P2eSpin) == 16);

#endif
