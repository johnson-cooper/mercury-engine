#ifndef PS2_AUDIO_H
#define PS2_AUDIO_H

#include "p2e/runtime.h"
#include "p2e_features.h"
#if P2E_FEATURE_AUDIO
#include "../iop/audio_rpc.h"

// Sound entries in the PAK are SPU2 ADPCM (P2eSoundHeader). The main loop owns
// the calls; the backend owns the SPU2 and whatever IOP modules it needs.
// Sounds with a stream_offset are read and played by the IOP alone.

// Once, after the PAK is validated. `path` is GAME.PAK as the IOP must open it.
// A non-null return is a terminal error.
const char *audio_init(const P2ePak *pak, const char *path);
// Module startup failed before playback. No audio RPCs will be submitted.
const char *audio_silent_reason(void);
// After a world is loaded: stop the last one's loops, and start the scene's
// music, or keep it if unchanged.
void audio_scene(const P2eWorld *world);
// After the update steps of a frame: apply the world's volume changes, give
// world->sounds and world->loops their voices (p2e/mixer.h) and reset what was
// taken.
void audio_update(P2eWorld *world);
// Send queued commands now, before the main loop stops to load.
void audio_flush(void);
// The latest sample, asked for twice a second. 0 until there is one.
int audio_status(AudioStatus *status);
#else
// A missing audio device also consumes the frame's sound events.
static inline void audio_update(P2eWorld *world) { world->sound_count = 0; }
static inline void audio_scene(const P2eWorld *world) { (void)world; }
#endif

#if P2E_FEATURE_MUSIC_STREAM
// While locked the music stream leaves the storage devices to the EE; it plays
// on from its buffers. Does nothing until music has been streamed.
void audio_lock(int lock);
#else
static inline void audio_lock(int lock) { (void)lock; }
#endif

#if P2E_FEATURE_MUSIC_STREAM && P2E_FEATURE_SECTORS
// The sector reader's own way to the same lock, from its thread: 1 if it was
// taken. It flushes nothing and prints nothing.
int audio_reader_lock(int lock);
// Music has been streamed: the lock is needed.
int audio_streaming(void);
#endif

#endif
