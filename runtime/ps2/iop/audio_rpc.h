#ifndef P2E_AUDIO_RPC_H
#define P2E_AUDIO_RPC_H

// Shared by both processors. RPC numbers >= SAMPLE_BASE are SPU2 byte
// destinations for an upload. The payload is the ADPCM itself.
enum {
    AUDIO_RPC = 0x50325344, AUDIO_PLAY = 1, AUDIO_FREE = 2,
    SAMPLE_BASE = 0x10000, SAMPLE_END = 0x1c0000, UPLOAD_BYTES = 16384,
    EFFECT_VOICES = 16
};

typedef struct {
    unsigned address, pitch;
} Sample;

typedef struct {
    unsigned key_on, key_off;
    Sample voice[1 + EFFECT_VOICES]; // voice 0 is reserved for music
} Playback;

#endif
