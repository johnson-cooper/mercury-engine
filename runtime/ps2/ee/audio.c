#include "audio.h"
#if P2E_FEATURE_AUDIO
#include "crash.h"
#include "p2e/mixer.h"
#include "profile.h"

#include <stdio.h>
#include <string.h>
#include <kernel.h>
#include <timer.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include "libsd_irx.h"
#include "p2audio_irx.h"

// Each sample starts on a 64-byte DMA boundary, so padding is under 64 bytes each.
P2E_STATIC_ASSERT(sample_budget, P2E_SPU_SAMPLE_BYTES + 63 * P2E_MAX_ASSETS <= SAMPLE_END - SAMPLE_BASE);
P2E_STATIC_ASSERT(voice_budget, EFFECT_VOICES == P2E_EFFECT_VOICES && EFFECT_VOICES < 24);
P2E_STATIC_ASSERT(playback_packet, sizeof(Playback) % 16 == 0);
P2E_STATIC_ASSERT(stream_packet, sizeof(StreamRequest) % 16 == 0 && sizeof(StreamRequest) <= UPLOAD_BYTES);

// A status request waits behind commands; after this many frames it goes first.
enum { STATUS_FRAMES = 30, STATUS_PATIENCE = 30 };

static SifRpcClientData_t client ALIGNED(64);
static Sample samples[P2E_MAX_ASSETS];
#if P2E_FEATURE_MUSIC_STREAM
static struct {
    unsigned offset, size;
} streams[P2E_MAX_ASSETS]; // size 0: the sample is in SPU2 memory
static StreamRequest request ALIGNED(64);
static int stream_queued, stream_playing, streamed;
static const char *path;
#else
enum { stream_queued = 0 };
#endif
static Playback pending, sending ALIGNED(64);
static unsigned status_reply[48] ALIGNED(64);
P2E_STATIC_ASSERT(status_packet, sizeof(AudioStatus) % 16 == 0 && sizeof(AudioStatus) <= sizeof status_reply);
static volatile int busy, have_status, sampling;
static int status_due;
static const char *silent;
static P2eMixer mixer;
static unsigned music = P2E_NONE, frames;

static int load_driver(void *irx, unsigned bytes)
{
    int status = -1;
    return SifExecModuleBuffer(irx, bytes, 0, NULL, &status) >= 0 && status == 0;
}

static const char *start_service(void)
{
    if (sbv_patch_enable_lmb() < 0) return "Cannot enable IOP module loading";
    if (!load_driver(libsd_irx, size_libsd_irx)) return "Cannot load SPU2 driver";
    if (!load_driver(p2audio_irx, size_p2audio_irx)) return "Cannot start audio service";
    for (unsigned tries = 0; tries < 128; ++tries) {
        if (sceSifBindRpc(&client, AUDIO_RPC, 0) < 0) break;
        if (client.server) return NULL;
    }
    return "Cannot bind audio service";
}

static int upload(unsigned address, const uint8_t *data, unsigned bytes)
{
    static int reply[16] ALIGNED(64);
    while (bytes) {
        int size = bytes > UPLOAD_BYTES ? UPLOAD_BYTES : bytes;
        if (sceSifCallRpc(&client, address, 0, (void *)data, size, reply, 16, NULL, NULL) < 0 ||
            *(volatile int *)UNCACHED_SEG(reply) != size)
            return 0;
        address += size;
        data += size;
        bytes -= size;
    }
    return 1;
}

// Sounds are resident by contract (the cooker never puts one in a scene group),
// so everything SPU2 needs is uploaded once.
const char *audio_init(const P2ePak *pak, const char *pak_path)
{
    unsigned address = SAMPLE_BASE;
    p2e_mixer_init(&mixer);
#if P2E_FEATURE_MUSIC_STREAM
    path = pak_path;
#else
    (void)pak_path;
#endif
    for (unsigned i = 0; i < pak->header->asset_count; ++i) {
        if (pak->entries[i].type != P2E_ASSET_SOUND) continue;
        const P2eSoundHeader *sound = p2e_pak_blob(pak, i);
        if (!sound) return "Sound data is not resident in GAME.PAK";
        if (!client.server) {
            silent = start_service();
            if (silent) {
                client.server = NULL;
                return NULL;
            }
        }
        samples[i].address = address;
        samples[i].pitch = (sound->sample_rate * 4096u + 24000u) / 48000u;
        if (sound->stream_offset) {
#if P2E_FEATURE_MUSIC_STREAM
            if (strlen(path) >= STREAM_PATH) return "The GAME.PAK path is too long to stream from";
            streams[i].offset = sound->stream_offset;
            streams[i].size = sound->data_size;
            continue;
#else
            return "GAME.PAK requires streamed music";
#endif
        }
        if (sound->data_size > SAMPLE_END - address ||
            !upload(address, (const uint8_t *)sound + sound->data_offset, sound->data_size))
            return "SPU2 sample upload failed";
        crash.asset = i;
        address += (sound->data_size + 63u) & ~63u;
    }
    return NULL;
}

const char *audio_silent_reason(void)
{
    return silent;
}

static void complete(void *arg)
{
    if (arg) {
        sampling = 0;
        have_status = 1;
    }
    busy = 0;
}

// One command at a time. The DMA source stays untouched until the IOP replies.
static int call(int command, void *data, int size, void *reply, int reply_size, void *status)
{
    busy = 1;
    if (sceSifCallRpc(&client, command, SIF_RPC_M_NOWAIT, data, size, reply, reply_size,
                      complete, status) < 0) {
        busy = 0;
        return 0;
    }
    return 1;
}

// The voice's volume registers, from the mixer's gains.
static void set_level(unsigned voice)
{
    const unsigned base = voice ? EFFECT_LEVEL : MUSIC_LEVEL;
    uint32_t left, right;
    p2e_mixer_gain(&mixer, voice, &left, &right);
    pending.volume[voice].left = p2e_mixer_level(base, left);
    pending.volume[voice].right = p2e_mixer_level(base, right);
    pending.set_volume |= 1u << voice;
}

// A voice's pitch register: its sample's, times the mixer's rate.
static unsigned pitch_of(unsigned voice)
{
    return (samples[mixer.voice[voice].sound].pitch * mixer.voice[voice].pitch + P2E_GAIN_ONE / 2) / P2E_GAIN_ONE;
}

// Adds an effect's or the mixer's choices to the next command. The music's
// sample and key belong to audio_scene.
static void apply(P2eMix mix)
{
    for (unsigned voice = 0; voice <= EFFECT_VOICES; ++voice) {
        const unsigned bit = 1u << voice;
        if (mix.stopped & bit) {
            pending.key_on &= ~bit;
            pending.key_off |= bit;
        }
        if (mix.started & bit) {
            pending.voice[voice].address = samples[mixer.voice[voice].sound].address;
            pending.voice[voice].pitch = pitch_of(voice);
            pending.key_off &= ~bit;
            pending.key_on |= bit;
        } else if (mix.pitch & bit) {
            pending.voice[voice].pitch = pitch_of(voice);
            pending.set_pitch |= bit;
        }
        if (mix.levels & bit) set_level(voice);
    }
}

static int commands_waiting(void)
{
    return pending.key_on | pending.key_off | pending.set_volume | pending.set_pitch;
}

static int send_status(void)
{
    sampling = 1;
    if (!call(AUDIO_STATUS, NULL, 0, status_reply, sizeof(AudioStatus), status_reply)) {
        sampling = 0;
        return 0;
    }
    status_due = 0;
    return 1;
}

static void submit(void)
{
    // Retry a busy SIF next frame, retaining the latest command for each
    // physical voice. A stream change goes before the key-on that follows it.
    if (busy || !client.server) return;
#if P2E_FEATURE_MUSIC_STREAM
    if (stream_queued) {
        if (call(AUDIO_STREAM, &request, sizeof request, NULL, 0, NULL)) stream_queued = 0;
        return;
    }
#endif
    // status_due counts the frames a status request has waited.
    if (status_due > STATUS_PATIENCE && send_status()) return;
    if (commands_waiting()) {
        sending = pending;
        if (call(AUDIO_PLAY, &sending, sizeof sending, NULL, 0, NULL))
            pending.key_on = pending.key_off = pending.set_volume = pending.set_pitch = 0;
    } else if (status_due) {
        send_status();
    }
}

static int wait_idle(void)
{
    u64 deadline = GetTimerSystemTime() + kBUSCLK;
    while (busy)
        if (GetTimerSystemTime() >= deadline) return 0;
    return 1;
}

void audio_flush(void)
{
    status_due = 0;
    while (client.server && (stream_queued || commands_waiting())) {
        if (!wait_idle()) return;
        submit();
    }
    wait_idle();
}

#if P2E_FEATURE_MUSIC_STREAM
void audio_lock(int lock)
{
    static LockRequest message ALIGNED(64);
    if (!streamed) return;
    audio_flush(); // the request that starts a stream must be there first
    message.lock = lock;
    if (!wait_idle() ||
        sceSifCallRpc(&client, AUDIO_LOCK, 0, &message, sizeof message, NULL, 0, NULL, NULL) < 0)
        printf("P2E ERROR audio service does not answer\n");
}
#endif

#if P2E_FEATURE_MUSIC_STREAM && P2E_FEATURE_SECTORS
int audio_streaming(void) { return streamed; }

// A client and a server of its own: the main thread's calls are in flight at any
// time, and a server takes one request at a time.
int audio_reader_lock(int lock)
{
    static SifRpcClientData_t reader ALIGNED(64);
    static LockRequest message ALIGNED(64);
    for (unsigned tries = 0; !reader.server && tries < 128; ++tries)
        if (sceSifBindRpc(&reader, AUDIO_LOCK_RPC, 0) < 0) break;
    if (!reader.server) return 0;
    message.lock = lock;
    return sceSifCallRpc(&reader, AUDIO_LOCK, 0, &message, sizeof message, NULL, 0, NULL, NULL) >= 0;
}
#endif

void audio_scene(const P2eWorld *world)
{
    if (!client.server) return;
    apply(p2e_mixer_scene(&mixer, world)); // stops the old loops, starts the fade
    if (music == world->scene->music) {
        submit();
        return;
    }
    music = world->scene->music;
#if P2E_FEATURE_MUSIC_STREAM
    int stream = music != P2E_NONE && streams[music].size;
    if (stream || stream_playing) {
        wait_idle(); // an earlier request may still be on its way
        memset(&request, 0, sizeof request);
        if (stream) {
            request.offset = streams[music].offset;
            request.size = streams[music].size;
            request.pitch = samples[music].pitch;
            set_level(0);
            request.volume = pending.volume[0].left | (unsigned)pending.volume[0].right << 16;
            strcpy(request.path, path); // length checked in audio_init
            streamed = 1;
        }
        stream_queued = 1;
        stream_playing = stream;
    }
    if (stream) {
        // The IOP keys voice 0 off and on itself.
        pending.key_on &= ~1u;
        pending.key_off &= ~1u;
        submit();
        return;
    }
#endif
    if (music == P2E_NONE) {
        pending.key_on &= ~1u;
        pending.key_off |= 1;
    } else {
        pending.voice[0] = samples[music];
        set_level(0);
        pending.key_off &= ~1u;
        pending.key_on |= 1;
    }
    submit();
}

void audio_update(P2eWorld *world)
{
    if (!client.server) {
        world->sound_count = world->sound_steps = world->bus_set = 0;
        return;
    }
    apply(p2e_mixer_update(&mixer, world));
    if (status_due) ++status_due;
    else if (++frames % STATUS_FRAMES == 0) status_due = 1;
    submit();
}

int audio_status(AudioStatus *status)
{
    if (!have_status || sampling) return 0; // never read while the IOP writes
    memcpy(status, UNCACHED_SEG(status_reply), sizeof *status);
    return 1;
}
#endif
