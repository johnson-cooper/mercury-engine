#include <loadcore.h>
#include "irx_imports.h"
#include "audio_rpc.h"

IRX_ID("p2audio", 1, 0);

enum { CORE = 1 };
static union {
    unsigned char adpcm[UPLOAD_BYTES];
    Playback playback;
} request __attribute__((aligned(64)));

static int upload(int address, int size)
{
    if (address < SAMPLE_BASE || size <= 0 || size > UPLOAD_BYTES ||
        address > SAMPLE_END - size || (address & 63) || (size & 15))
        return -1;

    // libsd transfers whole 64-byte DMA blocks, including the final one.
    int padded = (size + 63) & ~63;
    for (int i = size; i < padded; ++i) request.adpcm[i] = 0;
    if (sceSdVoiceTrans(0, SD_TRANS_WRITE, request.adpcm, (u32 *)address, padded) != padded)
        return -1;
    // libsd's blocking status call has no timeout. Only poll during startup.
    for (int i = 0; i < 1000; ++i) {
        if (sceSdVoiceTransStatus(0, 0)) return size;
        DelayThread(100);
    }
    return -1;
}

static void play(const Playback *batch)
{
    if (batch->key_off) sceSdSetSwitch(CORE | SD_SWITCH_KOFF, batch->key_off);
    for (unsigned i = 0; i <= EFFECT_VOICES; ++i) {
        if (!(batch->key_on & (1u << i))) continue;
        unsigned v = SD_VOICE(CORE, i);
        sceSdSetAddr(v | SD_VADDR_SSA, batch->voice[i].address);
        sceSdSetParam(v | SD_VPARAM_PITCH, batch->voice[i].pitch);
    }
    if (batch->key_on) sceSdSetSwitch(CORE | SD_SWITCH_KON, batch->key_on);
}

static void *dispatch(int command, void *data, int size)
{
    static int result[4] __attribute__((aligned(16)));
    if (command == AUDIO_FREE) {
        result[0] = QueryTotalFreeMemSize();
    } else if (command == AUDIO_PLAY && size == sizeof(Playback)) {
        play(data);
        result[0] = 0;
    } else {
        result[0] = upload(command, size);
    }
    return result;
}

static void serve(void *arg)
{
    static SifRpcDataQueue_t queue;
    static SifRpcServerData_t server;
    (void)arg;
    sceSifInitRpc(0);
    sceSifSetRpcQueue(&queue, GetThreadId());
    sceSifRegisterRpc(&server, AUDIO_RPC, dispatch, &request, NULL, NULL, &queue);
    sceSifRpcLoop(&queue);
}

int _start(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    if (sceSdInit(0) < 0) return MODULE_NO_RESIDENT_END;
    // Core 1 drives the output. Keep libsd's dry L/R routing and effects off.
    sceSdSetParam(CORE | SD_PARAM_MVOLL, 0x3fff);
    sceSdSetParam(CORE | SD_PARAM_MVOLR, 0x3fff);
    for (unsigned i = 0; i <= EFFECT_VOICES; ++i) {
        unsigned v = SD_VOICE(CORE, i);
        unsigned volume = i ? 0x2800 : 0x1800;
        sceSdSetParam(v | SD_VPARAM_VOLL, volume);
        sceSdSetParam(v | SD_VPARAM_VOLR, volume);
        // Instant attack and release; full level until ADPCM end or KOFF. Decay
        // always takes one step, so it uses the slowest rate (15): rate 0 halves
        // the envelope before the sustain level is checked.
        sceSdSetParam(v | SD_VPARAM_ADSR1, SD_SET_ADSR1(SD_ADSR_AR_LINEARi, 0, 15, 15));
        sceSdSetParam(v | SD_VPARAM_ADSR2, SD_SET_ADSR2(SD_ADSR_SR_LINEARi, 127, SD_ADSR_RR_LINEARd, 0));
    }
    static iop_thread_t thread = {TH_C, 0, serve, 4096, 24};
    int id = CreateThread(&thread);
    if (id <= 0) return MODULE_NO_RESIDENT_END;
    if (StartThread(id, NULL) < 0) {
        DeleteThread(id);
        return MODULE_NO_RESIDENT_END;
    }
    return MODULE_RESIDENT_END;
}
