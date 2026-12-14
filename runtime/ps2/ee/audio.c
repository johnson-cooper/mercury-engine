#include "audio.h"
#include "profile.h"
#include "../iop/audio_rpc.h"

#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include "libsd_irx.h"
#include "p2audio_irx.h"

// Each sample starts on a 64-byte DMA boundary, so padding is under 64 bytes each.
P2E_STATIC_ASSERT(sample_budget, P2E_SPU_SAMPLE_BYTES + 63 * P2E_MAX_ASSETS <= SAMPLE_END - SAMPLE_BASE);
P2E_STATIC_ASSERT(voice_budget, EFFECT_VOICES >= P2E_MAX_SOUND_EVENTS && EFFECT_VOICES < 24);
P2E_STATIC_ASSERT(playback_packet, sizeof(Playback) % 16 == 0);

static SifRpcClientData_t client ALIGNED(64);
static Sample samples[P2E_MAX_ASSETS];
static Playback pending, sending ALIGNED(64);
static volatile int busy;
static unsigned music = P2E_NONE, next_effect;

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

const char *audio_init(const P2ePak *pak)
{
    unsigned address = SAMPLE_BASE;
    for (unsigned i = 0; i < pak->header->asset_count; ++i) {
        if (pak->entries[i].type != P2E_ASSET_SOUND) continue;
        if (!client.server) {
            const char *error = start_service();
            if (error) return error;
        }
        const P2eSoundHeader *sound = p2e_pak_blob(pak, i);
        samples[i].address = address;
        samples[i].pitch = (sound->sample_rate * 4096u + 24000u) / 48000u;
        if (sound->data_size > SAMPLE_END - address ||
            !upload(address, (const uint8_t *)sound + sound->data_offset, sound->data_size))
            return "SPU2 sample upload failed";
        address += (sound->data_size + 63u) & ~63u;
    }
    return NULL;
}

static void complete(void *arg)
{
    (void)arg;
    busy = 0;
}

#if P2E_PROFILE
static unsigned free_reply[16] ALIGNED(64);
static int requested;

void audio_sample_iop(void)
{
    requested = 0;
    if (!client.server || busy) return;
    busy = 1;
    if (sceSifCallRpc(&client, AUDIO_FREE, SIF_RPC_M_NOWAIT, NULL, 0, free_reply, 16,
                      complete, NULL) < 0)
        busy = 0;
    else
        requested = 1;
}

int audio_iop_free(unsigned *bytes)
{
    if (!requested || busy) return 0;
    *bytes = *(volatile unsigned *)UNCACHED_SEG(free_reply);
    return 1;
}
#endif

static void submit(void)
{
    // Keep the DMA source immutable until the IOP replies. Retry a busy SIF
    // next frame, retaining the latest command for each physical voice.
    if (busy || !(pending.key_on | pending.key_off)) return;
    sending = pending;
    busy = 1;
    if (sceSifCallRpc(&client, AUDIO_PLAY, SIF_RPC_M_NOWAIT, &sending, sizeof sending,
                      NULL, 0, complete, NULL) < 0) {
        busy = 0;
        return;
    }
    pending.key_on = pending.key_off = 0;
}

void audio_scene(const P2eWorld *world)
{
    if (music == world->scene->music) return;
    music = world->scene->music;
    if (music == P2E_NONE) {
        pending.key_on &= ~1u;
        pending.key_off = 1;
    } else {
        pending.voice[0] = samples[music];
        pending.key_off = 0;
        pending.key_on |= 1;
    }
    submit();
}

void audio_update(P2eWorld *world)
{
    // Round-robin steals the least recently started effect, never the music.
    for (unsigned i = 0; i < world->sound_count; ++i) {
        unsigned voice = 1 + next_effect;
        next_effect = (next_effect + 1) % EFFECT_VOICES;
        pending.voice[voice] = samples[world->sounds[i]];
        pending.key_on |= 1u << voice;
    }
    world->sound_count = 0;
    submit();
}
