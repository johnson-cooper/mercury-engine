// World sectors on the console: a fixed slot of memory and of GS memory per
// resident sector, filled by a thread of its own while frames go on.
#ifndef PS2_SECTORS_H
#define PS2_SECTORS_H

#include "p2e/game.h"
#include "p2e/runtime.h"
#include "p2e_features.h"

#if P2E_FEATURE_SECTORS
// Once the scene's group and textures are loaded: reserve its slots behind the
// group and load what the start view holds. A non-null return is terminal.
const char *sectors_begin(P2eWorld *world, P2ePak *pak, uint32_t scene_entry);
// Before another scene is loaded: wait for the reader and empty the slots.
void sectors_end(P2ePak *pak);
// Once a frame, between drawing: release what the world has let go of, place
// what has arrived and start the next read. A non-null return is terminal.
const char *sectors_update(P2eWorld *world, P2ePak *pak);
// A read may be in flight: printing now would wait for it.
int sectors_reading(void);
// Keeps the reader off the PAK's device, for a save on a memory card.
void sectors_device(int lock);
// Memory the slots take.
size_t sectors_bytes(void);
#else
static inline const char *sectors_begin(P2eWorld *world, P2ePak *pak, uint32_t scene_entry)
{
    (void)world, (void)pak, (void)scene_entry;
    return NULL;
}
static inline void sectors_end(P2ePak *pak) { (void)pak; }
static inline const char *sectors_update(P2eWorld *world, P2ePak *pak)
{
    (void)world, (void)pak;
    return NULL;
}
static inline int sectors_reading(void) { return 0; }
static inline void sectors_device(int lock) { (void)lock; }
static inline size_t sectors_bytes(void) { return 0; }
#endif

#endif
