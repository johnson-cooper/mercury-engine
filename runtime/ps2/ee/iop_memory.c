#include "probe.h"

#if P2E_MEMSTATS
#include "../iop/probe/probe.h"
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <timer.h>
#include "p2probe_irx.h"

static SifRpcClientData_t client ALIGNED(64);
static unsigned reply[16] ALIGNED(64);
static volatile int ready;
static int active, pending, valid;
static unsigned requested;
static IopMemory latest;

static void complete(void *arg)
{
    (void)arg;
    ready = 1;
}

static int request(unsigned frame)
{
    ready = 0;
    requested = frame;
    return pending = sceSifCallRpc(&client, 1, SIF_RPC_M_NOWAIT, NULL, 0, reply,
                                    sizeof(ProbeReply), complete, NULL) >= 0;
}

static void collect(void)
{
    if (!pending || !ready) return;
    const volatile ProbeReply *r = UNCACHED_SEG(reply);
    unsigned total = r->total, largest = r->largest;
    pending = 0;
    // Sysmem queries are separate. Ignore inconsistent snapshots.
    if (total > 2 * 1024 * 1024 || largest > total) return;
    latest.total = total;
    latest.largest = largest;
    latest.frame = requested;
    if (!valid || total < latest.minimum) latest.minimum = total;
    valid = 1;
}

int probe_start(void)
{
    int status = -1;
    if (sbv_patch_enable_lmb() < 0 ||
        SifExecModuleBuffer(p2probe_irx, size_p2probe_irx, 0, NULL, &status) < 0 || status != 0)
        return 0;
    for (unsigned tries = 0; tries < 128; ++tries) {
        if (sceSifBindRpc(&client, PROBE_RPC, 0) < 0) return 0;
        if (!client.server) continue;
        active = 1;
        if (!request(0)) return 0;
        u64 deadline = GetTimerSystemTime() + kBUSCLK;
        while (!ready && GetTimerSystemTime() < deadline) {}
        collect();
        return valid;
    }
    return 0;
}

void probe_update(unsigned frame)
{
    if (!active) return;
    collect();
    // Never reuse the buffer until completion, even after a lost reply.
    if (frame && frame % 30 == 0 && !pending) request(frame);
}

const IopMemory *probe_latest(void)
{
    return valid ? &latest : NULL;
}
#else
typedef int probe_disabled;
#endif
