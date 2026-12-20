/* Save data, shared by every platform. A platform supplies only `read` and
 * `write`; the layout, checksum and recovery live here.
 *
 * A slot is two files. Saving overwrites the older or damaged one with the next
 * sequence number, so a write cut short leaves the previous save intact.
 * Loading takes the newest valid file modulo 2^32, preferring A on ties. */
#ifndef P2E_SAVE_H
#define P2E_SAVE_H

#include "p2e/runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_SAVE_SLOTS 3u
#define P2E_SAVE_MAGIC P2E_FOURCC('P', '2', 'S', 'V')
#define P2E_SAVE_VERSION 1u /* legacy P2eSaveFile and its helpers */
#define P2E_SAVE_V1_VARS 64u /* fixed variable count of schema 1..3 saves */
#define P2E_SAVE_SCHEMA_VERSION 4u /* written by p2e_save_slot */
#define P2E_SAVE_MAX_BYTES 10368
#define P2E_SAVE_READ_BYTES (P2E_SAVE_MAX_BYTES + 1) /* detect trailing data */

enum { P2E_REQUEST_NONE, P2E_REQUEST_SAVE, P2E_REQUEST_LOAD };

enum {
    P2E_SAVE_IDLE,      /* nothing requested yet */
    P2E_SAVE_OK,
    P2E_SAVE_EMPTY,     /* the slot has no save */
    P2E_SAVE_CORRUPT,   /* files exist, none is valid */
    P2E_SAVE_NO_DEVICE, /* no memory card, or it cannot be used */
    P2E_SAVE_FULL,
    P2E_SAVE_IO_ERROR,
    P2E_SAVE_CAPACITY,  /* scene exceeds a snapshot record limit */
    P2E_SAVE_STATE_VERSION /* script identity or layout version changed */
};

/* Version 1 only. Later schemas use a byte stream, never a struct image. */
typedef struct P2eSaveFile {
    uint32_t magic, version, game_id, sequence;
    uint64_t scene_id; /* asset_id of the scene to resume */
    uint32_t var_count, checksum; /* CRC-32 of the file with this field zero */
    int32_t var[P2E_SAVE_V1_VARS];
} P2eSaveFile;
P2E_STATIC_ASSERT(save_file, sizeof(P2eSaveFile) == 32 + 4 * P2E_SAVE_V1_VARS);

/* File names are short ASCII ("slot0a.sav"), relative to the game's own save
 * directory, which the platform names from the PAK header's game_id. */
typedef struct P2eStorage {
    void *ctx;
    /* Read up to capacity (P2E_SAVE_READ_BYTES) or EOF. Return the byte count,
     * 0 for a missing file, or a negated P2E_SAVE_* on error. */
    int (*read)(void *ctx, const char *name, void *data, int capacity);
    /* Creates or replaces the file. 0, or a negated P2E_SAVE_*. */
    int (*write)(void *ctx, const char *name, const void *data, int size);
} P2eStorage;

uint32_t p2e_save_checksum(const P2eSaveFile *file);
int p2e_save_valid(const P2eSaveFile *file, int size, uint32_t game_id);

/* Each returns a P2E_SAVE_* status. */
uint32_t p2e_save_slot(const P2eStorage *storage, const P2eWorld *w, uint32_t slot);
/* Restores the variables into `game` and gives the scene entry to resume. */
uint32_t p2e_load_slot(const P2eStorage *storage, const P2ePak *pak, uint32_t slot, P2eGame *game, uint32_t *scene_entry);

/* Platform: call after each p2e_world_update. Carries out a pending request,
 * records its status, and after a load sets w->next_scene. `storage` may be
 * NULL when there is nowhere to save. */
void p2e_save_service(P2eWorld *w, const P2eStorage *storage);

#ifdef __cplusplus
}
#endif
#endif
