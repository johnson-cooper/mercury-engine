#ifndef P2E_AUDIO_RPC_H
#define P2E_AUDIO_RPC_H

// Shared by both processors. RPC numbers >= SAMPLE_BASE are SPU2 byte
// destinations for an upload. The payload is the ADPCM itself.
enum {
    AUDIO_RPC = 0x50325344,
    // Takes only AUDIO_LOCK, for the sector reader. A server holds one request at
    // a time, whoever sent it: two threads must never share one.
    AUDIO_LOCK_RPC = 0x50325345,
    AUDIO_PLAY = 1,   // Playback
    AUDIO_STATUS = 2, // nothing in, AudioStatus out
    AUDIO_STREAM = 3, // StreamRequest: replace or stop the streamed music
    AUDIO_LOCK = 4,   // LockRequest: keep the stream's file reads off the device
    SAMPLE_BASE = 0x10000, SAMPLE_END = 0x1b8000, UPLOAD_BYTES = 16384,
    EFFECT_VOICES = 16,
    // Volume registers at full gain; a voice's level is scaled from these.
    MUSIC_LEVEL = 0x1800, EFFECT_LEVEL = 0x2800,

    // Streamed music: the SPU2 loops over a ring of two halves, fed from a
    // ring of slots in IOP memory that the file is read into.
    STREAM_HALF = 8192,
    STREAM_SPU = SAMPLE_END, // 2 * STREAM_HALF bytes of SPU2 memory
    STREAM_SLOTS = 8,        // of STREAM_HALF bytes each, in IOP memory
    STREAM_PATH = 240
};

typedef struct {
    unsigned address, pitch;
} Sample;

typedef struct {
    unsigned short left, right; // SPU2 voice volume registers
} Volume;

// One bit per voice in each mask; voice 0 is reserved for music.
typedef struct {
    unsigned key_on, key_off;
    unsigned set_volume; // applied before key_on, without restarting a voice
    unsigned set_pitch;  // voice[].pitch alone, without restarting a voice
    Sample voice[1 + EFFECT_VOICES];
    Volume volume[1 + EFFECT_VOICES];
    unsigned short padding[2];
} Playback;

typedef struct {
    unsigned offset, size, pitch; // size 0 stops; the data is a whole loop
    unsigned volume;              // voice 0's registers: left, and right in the high half
    char path[STREAM_PATH];
} StreamRequest;

typedef struct {
    unsigned lock, reserved[3];
} LockRequest;

// Counters since boot. `played` counts bytes the voice has finished, `loops`
// the loop ends among them, `underruns` halves it had to replace with silence.
// `volume`, `pitch` and `envelope` are every voice's volume, pitch and envelope
// registers, read back from the SPU2. An envelope above 0 is a voice sounding.
typedef struct {
    unsigned iop_free, starts, played, loops;
    unsigned underruns, read_errors, opens, closes;
    Volume volume[1 + EFFECT_VOICES];
    unsigned short pitch[1 + EFFECT_VOICES], envelope[1 + EFFECT_VOICES];
    unsigned short padding[4];
} AudioStatus;

#endif
