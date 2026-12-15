#include "diagnostic.h"

#include <delaythread.h>
#include <errno.h>
#include <kernel.h>
#include <loadfile.h>
#include <lwip/sockets.h>
#include <netman.h>
#include <netman_rpc.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcomment"  /* PS2Build v2026.11.11 ps2ip.h comment */
#include <ps2ip.h>
#pragma GCC diagnostic pop
#include <sifrpc.h>
#include <stdio.h>
#include <string.h>
#include <timer.h>
#include "dev9_irx.h"
#include "netman_irx.h"
#include "smap_irx.h"

// Override in the diagnostic build. The default exercises setup without sending UDP.
#ifndef P2E_NET_SERVER_IP
#define P2E_NET_SERVER_IP 0
#endif
#ifndef P2E_NET_SERVER_PORT
#define P2E_NET_SERVER_PORT 0
#endif
#if (P2E_NET_SERVER_IP == 0) != (P2E_NET_SERVER_PORT == 0) || P2E_NET_SERVER_PORT > 65535
#error "Set both an IPv4 address and valid port for the diagnostic endpoint"
#endif

enum { MAX_DATAGRAM = 1200, ATTEMPTS = 3, POLL_US = 5000 };
static SifRpcClientData_t rpc ALIGNED(64);
static unsigned char outgoing[MAX_DATAGRAM], incoming[MAX_DATAGRAM + 1];

static int load(const char *name, void *irx, unsigned size, unsigned serial)
{
    int status = -1;
    netprobe_step(name);
    const int id = SifExecModuleBuffer(irx, size, 0, NULL, &status);
    return netprobe_result(name, id >= 0 && status == 0, id < 0 ? id : status) &&
           netprobe_sample(name, serial);
}

static int bind_netman(void)
{
    const u64 deadline = GetTimerSystemTime() + 2ull * kBUSCLK;
    do {
        if (sceSifBindRpc(&rpc, NETMAN_RPC_NUMBER, SIF_RPC_M_NOWAIT) < 0) return 0;
        while (sceSifCheckStatRpc(&rpc)) {
            if (GetTimerSystemTime() >= deadline) return 0;
            DelayThread(POLL_US);
        }
        if (rpc.server) return 1;
        DelayThread(POLL_US);
    } while (GetTimerSystemTime() < deadline);
    return 0;
}

static int dhcp(void)
{
    t_ip_info info;
    char name[] = "sm0";
    if (!ps2ip_getconfig(name, &info)) return -1;
    info.dhcp_enabled = 1;
    if (!ps2ip_setconfig(&info)) return -2;

    const u64 deadline = GetTimerSystemTime() + 15ull * kBUSCLK;
    do {
        if (!ps2ip_getconfig(name, &info)) return -3;
        if (info.dhcp_status == DHCP_STATE_BOUND && info.ipaddr.s_addr) {
            printf("P2E netprobe step=dhcp address=%s\n", inet_ntoa(info.ipaddr));
            return 0;
        }
        DelayThread(50000);
    } while (GetTimerSystemTime() < deadline);
    return -(int)(100 + info.dhcp_status);
}

static int would_block(void)
{
    return errno == EAGAIN || errno == EWOULDBLOCK;
}

static int echo(int socket, const struct sockaddr_in *server, unsigned length)
{
    for (unsigned attempt = 0; attempt < ATTEMPTS; ++attempt) {
        memcpy(outgoing, "M013", 4);
        outgoing[4] = (unsigned char)attempt;
        for (unsigned i = 5; i < length; ++i) outgoing[i] = (unsigned char)(i + attempt);

        const u64 sent = GetTimerSystemTime();
        const ssize_t written = lwip_sendto(socket, outgoing, length, 0,
                                          (const struct sockaddr *)server, sizeof *server);
        if (written < 0 && would_block()) {
            DelayThread(100000);
            continue;
        }
        if (written != (ssize_t)length) return written < 0 ? -errno : -1;

        do {
            struct sockaddr_in from;
            socklen_t from_length = sizeof from;
            const ssize_t count = lwip_recvfrom(socket, incoming, sizeof incoming, 0,
                                                (struct sockaddr *)&from, &from_length);
            if (count < 0 && !would_block()) return -errno;
            if (count == (ssize_t)length && from_length >= sizeof from &&
                from.sin_family == AF_INET && from.sin_addr.s_addr == server->sin_addr.s_addr &&
                from.sin_port == server->sin_port && !memcmp(outgoing, incoming, length)) {
                const u64 usec = (GetTimerSystemTime() - sent) * 1000000ull / kBUSCLK;
                printf("P2E netprobe step=echo result=PASS bytes=%u attempt=%u rtt_us=%u\n",
                       length, attempt + 1u, (unsigned)usec);
                fflush(stdout);
                return 0;
            }
            DelayThread(POLL_US);
        } while (GetTimerSystemTime() - sent < kBUSCLK);
    }
    return -ETIMEDOUT;
}

static int probe_socket(const struct sockaddr_in *server)
{
    const int fd = lwip_socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return netprobe_result("socket", 0, -errno);
    struct sockaddr_in local = {0};
    local.sin_family = AF_INET;
    local.sin_len = sizeof local;
    unsigned long nonblocking = 1;
    int code = lwip_bind(fd, (const struct sockaddr *)&local, sizeof local) < 0 ? -errno : 0;
    if (!code && lwip_ioctl(fd, FIONBIO, &nonblocking) < 0) code = -errno;
    if (!code) {
        const ssize_t count = lwip_recvfrom(fd, incoming, sizeof incoming, 0, NULL, NULL);
        code = count < 0 && would_block() ? 0 : -1;
    }
    int ok = netprobe_result("nonblocking", code == 0, code);
    if (ok && server->sin_port) {
        netprobe_step("echo");
        code = echo(fd, server, 32);
        if (!code) code = echo(fd, server, MAX_DATAGRAM);
        ok = netprobe_result("exchange", code == 0, code);
    } else if (ok) {
        puts("P2E netprobe step=exchange result=SKIP reason=no_endpoint");
    }
    code = lwip_close(fd);
    return netprobe_result("close", code == 0, code < 0 ? -errno : code) && ok;
}

int netprobe_run(void)
{
    if (!load("dev9", dev9_irx, size_dev9_irx, 30) ||
        !load("netman", netman_irx, size_netman_irx, 60) ||
        !load("smap", smap_irx, size_smap_irx, 90)) return 0;

    netprobe_step("netman-rpc");
    if (!netprobe_result("netman-rpc", bind_netman(), 0)) return 0;
    netprobe_step("netman-init");
    int code = NetManInit();
    if (!netprobe_result("netman-init", code == 0, code)) return 0;
    netprobe_step("ps2ip");
    struct ip4_addr local, mask, gateway;
    IP4_ADDR(&local, 169, 254, 0, 1);
    IP4_ADDR(&mask, 255, 255, 0, 0);
    IP4_ADDR(&gateway, 0, 0, 0, 0);
    code = ps2ipInit(&local, &mask, &gateway);
    if (!netprobe_result("ps2ip", code == 0, code)) return 0;
    if (!netprobe_sample("stack", 120)) return 0;

    netprobe_step("link");
    const u64 until = GetTimerSystemTime() + 8ull * kBUSCLK;
    do {
        code = NetManGetGlobalNetIFLinkState();
        if (code == NETMAN_NETIF_ETH_LINK_STATE_UP) break;
        DelayThread(50000);
    } while (GetTimerSystemTime() < until);
    if (!netprobe_result("link", code == NETMAN_NETIF_ETH_LINK_STATE_UP, code)) return 0;
    netprobe_step("dhcp");
    code = dhcp();
    if (!netprobe_result("dhcp", code == 0, code)) return 0;

    struct sockaddr_in server = {0};
    server.sin_family = AF_INET;
    server.sin_len = sizeof server;
    server.sin_addr.s_addr = htonl(P2E_NET_SERVER_IP);
    server.sin_port = htons(P2E_NET_SERVER_PORT);
    const int ok = probe_socket(&server);
    const int sampled = netprobe_sample("after", 150);
    return ok && sampled;
}
