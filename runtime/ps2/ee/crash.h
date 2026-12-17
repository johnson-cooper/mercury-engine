#ifndef P2E_PS2_CRASH_H
#define P2E_PS2_CRASH_H

// Never follow a game pointer from exception context.
enum {
    CR_BOOT, CR_PAK, CR_GROUP, CR_WORLD, CR_PAD, CR_VIDEO, CR_TEXTURE,
    CR_AUDIO, CR_CARD, CR_UPDATE, CR_DRAW, CR_PROFILE, CR_NETWORK
};

typedef struct {
    unsigned subsystem, scene, frame, heap, arena, asset, video;
} CrashContext;

extern volatile CrashContext crash;
void crash_install(void);

extern const char crash_build[];

#endif
