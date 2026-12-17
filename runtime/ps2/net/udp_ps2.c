// p2e/udp.h over the EE's lwIP (ps2ip). Nonblocking; needs ps2ipInit.
#include "network.h"

#if P2E_FEATURE_NETWORK
#include "p2e/net.h"
#include "p2e/udp.h"

#include <errno.h>
#include <lwip/sockets.h>
#include <string.h>

static struct sockaddr_in native_address(const P2eUdpEndpoint *endpoint)
{
    struct sockaddr_in native;
    memset(&native, 0, sizeof native);
    native.sin_len = sizeof native;
    native.sin_family = AF_INET;
    native.sin_port = htons(endpoint->port);
    memcpy(&native.sin_addr, endpoint->address, sizeof endpoint->address);
    return native;
}

static P2eUdpEndpoint endpoint_from(const struct sockaddr_in *native)
{
    P2eUdpEndpoint endpoint;
    memcpy(endpoint.address, &native->sin_addr, sizeof endpoint.address);
    endpoint.port = ntohs(native->sin_port);
    return endpoint;
}

static P2eUdpResult transfer_error(void)
{
    const int code = errno;
    if (code == EAGAIN || code == EWOULDBLOCK || code == EINTR || code == ENOBUFS || code == ENOMEM)
        return P2E_UDP_WOULD_BLOCK;
    if (code == EMSGSIZE) return P2E_UDP_TOO_LARGE;
    if (code == ECONNREFUSED || code == EHOSTUNREACH || code == ENETUNREACH) return P2E_UDP_UNREACHABLE;
    return P2E_UDP_ERROR;
}

P2eUdpResult p2e_udp_open(P2eUdpSocket *channel, const P2eUdpEndpoint *local)
{
    if (!channel || channel->open || !local) return P2E_UDP_INVALID;
    const int fd = lwip_socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return P2E_UDP_ERROR;
    const struct sockaddr_in address = native_address(local);
    unsigned long nonblocking = 1;
    if (lwip_bind(fd, (const struct sockaddr *)&address, sizeof address) < 0 ||
        lwip_ioctl(fd, FIONBIO, &nonblocking) < 0) {
        lwip_close(fd);
        return P2E_UDP_ERROR;
    }
    channel->descriptor = (uintptr_t)fd;
    channel->open = 1;
    return P2E_UDP_OK;
}

void p2e_udp_close(P2eUdpSocket *channel)
{
    if (!channel || !channel->open) return;
    lwip_close((int)channel->descriptor);
    channel->open = 0;
    channel->descriptor = 0;
}

P2eUdpResult p2e_udp_local(const P2eUdpSocket *channel, P2eUdpEndpoint *local)
{
    if (!channel || !channel->open || !local) return P2E_UDP_INVALID;
    struct sockaddr_in address;
    socklen_t length = sizeof address;
    if (lwip_getsockname((int)channel->descriptor, (struct sockaddr *)&address, &length) != 0 ||
        address.sin_family != AF_INET)
        return P2E_UDP_ERROR;
    *local = endpoint_from(&address);
    return P2E_UDP_OK;
}

P2eUdpResult p2e_udp_send(const P2eUdpSocket *channel, const P2eUdpEndpoint *peer,
                          const void *data, size_t length)
{
    if (!channel || !channel->open || !peer || !peer->port || !data || !length) return P2E_UDP_INVALID;
    if (length > P2E_NET_MAX_BYTES) return P2E_UDP_TOO_LARGE;
    const struct sockaddr_in address = native_address(peer);
    const ssize_t sent = lwip_sendto((int)channel->descriptor, data, length, 0,
                                     (const struct sockaddr *)&address, sizeof address);
    if (sent < 0) return transfer_error();
    return (size_t)sent == length ? P2E_UDP_OK : P2E_UDP_ERROR;
}

P2eUdpResult p2e_udp_receive(const P2eUdpSocket *channel, P2eUdpEndpoint *peer,
                             void *data, size_t capacity, size_t *length)
{
    static unsigned char bytes[P2E_NET_MAX_BYTES + 1u]; // one caller
    if (!channel || !channel->open || !peer || !data || !length) return P2E_UDP_INVALID;
    struct sockaddr_in from;
    socklen_t from_length = sizeof from;
    const ssize_t count = lwip_recvfrom((int)channel->descriptor, bytes, sizeof bytes, 0,
                                        (struct sockaddr *)&from, &from_length);
    if (count < 0) return transfer_error();
    if (count > (ssize_t)P2E_NET_MAX_BYTES) return P2E_UDP_TOO_LARGE;
    if (count == 0) return P2E_UDP_INVALID;
    if (from_length < sizeof from || from.sin_family != AF_INET) return P2E_UDP_ERROR;
    *length = (size_t)count;
    if (*length > capacity) return P2E_UDP_SHORT_BUFFER;
    memcpy(data, bytes, *length);
    *peer = endpoint_from(&from);
    return P2E_UDP_OK;
}

#endif
