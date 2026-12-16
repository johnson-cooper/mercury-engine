// GAME.PAK in memory: the resident part, and behind it the group of one scene.
// The buffer is fixed; the file may be far larger.
#ifndef PS2_LOADER_H
#define PS2_LOADER_H

#include "p2e/runtime.h"
#include "p2e_features.h"

// Once at boot: read the header and the resident part and validate them.
const char *loader_open(P2ePak *pak);
// Before p2e_world_init: make the scene's group the loaded one, replacing the
// previous one. Reads nothing if it already is. No GPU or VU transfer may still
// refer to the previous group. A non-null return is a terminal error.
const char *loader_scene(P2ePak *pak, uint32_t scene_entry);
#if P2E_FEATURE_SECTORS
// For the sector reader: [offset, offset + size) of GAME.PAK into `to`, with
// `lock` around each use of the device. Prints nothing.
const char *loader_read(uint32_t offset, void *to, uint32_t size, void (*lock)(int), unsigned *retries);
// The part of the buffer behind the current group, where the sector slots go.
unsigned char *loader_tail(size_t *free_bytes);
#endif
// Bytes of the buffer in use: the resident part plus the current group.
size_t loader_bytes(void);
size_t loader_capacity(void);

#endif
