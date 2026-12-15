#include <loadcore.h>
#include "irx_imports.h"
#include "probe.h"

IRX_ID("p2probe", 1, 0);

static void *sample(int command, void *data, int size)
{
    static ProbeReply reply __attribute__((aligned(16)));
    (void)command;
    (void)data;
    (void)size;
    reply.total = QueryTotalFreeMemSize();
    reply.largest = QueryMaxFreeMemSize();
    return &reply;
}

static void serve(void *arg)
{
    static SifRpcDataQueue_t queue;
    static SifRpcServerData_t server;
    static unsigned request[4] __attribute__((aligned(16)));
    (void)arg;
    sceSifInitRpc(0);
    sceSifSetRpcQueue(&queue, GetThreadId());
    sceSifRegisterRpc(&server, PROBE_RPC, sample, request, NULL, NULL, &queue);
    sceSifRpcLoop(&queue);
}

int _start(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    static iop_thread_t thread = {TH_C, 0, serve, 2048, 32};
    int id = CreateThread(&thread);
    if (id <= 0) return MODULE_NO_RESIDENT_END;
    if (StartThread(id, NULL) >= 0) return MODULE_RESIDENT_END;
    DeleteThread(id);
    return MODULE_NO_RESIDENT_END;
}
