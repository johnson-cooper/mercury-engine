#include "p2e/net.h"
#include "p2e/udp.h"

#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
typedef SOCKET NativeSocket;
typedef int AddressSize;
typedef int BufferSize;
typedef int TransferSize;
#define INVALID_NATIVE_SOCKET INVALID_SOCKET
#else
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int NativeSocket;
typedef socklen_t AddressSize;
typedef size_t BufferSize;
typedef ssize_t TransferSize;
#define INVALID_NATIVE_SOCKET (-1)
#endif

static int platform_start(void)
{
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return 0;
    if (data.wVersion != MAKEWORD(2, 2)) {
        WSACleanup();
        return 0;
    }
#endif
    return 1;
}

static void platform_close(NativeSocket fd)
{
#ifdef _WIN32
    if (fd != INVALID_NATIVE_SOCKET) closesocket(fd);
    WSACleanup();
#else
    if (fd != INVALID_NATIVE_SOCKET) close(fd);
#endif
}

static int configure(NativeSocket fd)
{
#ifdef _WIN32
    u_long enabled = 1;
    BOOL exclusive = TRUE;
    return ioctlsocket(fd, (long)FIONBIO, &enabled) == 0 &&
           setsockopt(fd, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&exclusive, (int)sizeof exclusive) == 0;
#else
    int flags = fcntl(fd, F_GETFL);
#if !defined(SOCK_CLOEXEC)
    int fd_flags = fcntl(fd, F_GETFD);
    if (fd_flags < 0 || fcntl(fd, F_SETFD, fd_flags | FD_CLOEXEC) != 0) return 0;
#endif
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

static P2eUdpResult transfer_error(void)
{
#ifdef _WIN32
    const int code = WSAGetLastError();
    if (code == WSAEWOULDBLOCK || code == WSAEINTR || code == WSAENOBUFS) return P2E_UDP_WOULD_BLOCK;
    if (code == WSAEMSGSIZE) return P2E_UDP_TOO_LARGE;
    if (code == WSAECONNRESET || code == WSAENETRESET || code == WSAEHOSTUNREACH ||
        code == WSAENETUNREACH) return P2E_UDP_UNREACHABLE;
#else
    const int code = errno;
    if (code == EAGAIN || code == EWOULDBLOCK || code == EINTR || code == ENOBUFS) return P2E_UDP_WOULD_BLOCK;
    if (code == EMSGSIZE) return P2E_UDP_TOO_LARGE;
    if (code == ECONNREFUSED || code == EHOSTUNREACH || code == ENETUNREACH) return P2E_UDP_UNREACHABLE;
#endif
    return P2E_UDP_ERROR;
}

static struct sockaddr_in native_address(const P2eUdpEndpoint *endpoint)
{
    struct sockaddr_in native;
    memset(&native, 0, sizeof native);
#ifdef __APPLE__
    native.sin_len = (uint8_t)sizeof native;
#endif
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

P2eUdpResult p2e_udp_open(P2eUdpSocket *channel, const P2eUdpEndpoint *local)
{
    if (!channel || channel->open || !local) return P2E_UDP_INVALID;
    if (!platform_start()) return P2E_UDP_ERROR;
#ifdef _WIN32
    NativeSocket fd = WSASocketW(AF_INET, SOCK_DGRAM, IPPROTO_UDP, NULL, 0,
                                WSA_FLAG_NO_HANDLE_INHERIT);
#elif defined(SOCK_CLOEXEC)
    NativeSocket fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, IPPROTO_UDP);
#else
    NativeSocket fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#endif
    const struct sockaddr_in addr = native_address(local);
    if (fd == INVALID_NATIVE_SOCKET || !configure(fd) ||
        bind(fd, (const struct sockaddr *)&addr, (AddressSize)sizeof addr) != 0) {
        platform_close(fd);
        return P2E_UDP_ERROR;
    }
    channel->descriptor = (uintptr_t)fd;
    channel->open = 1;
    return P2E_UDP_OK;
}

void p2e_udp_close(P2eUdpSocket *channel)
{
    if (!channel || !channel->open) return;
    platform_close((NativeSocket)channel->descriptor);
    channel->open = 0;
    channel->descriptor = 0;
}

P2eUdpResult p2e_udp_local(const P2eUdpSocket *channel, P2eUdpEndpoint *local)
{
    if (!channel || !channel->open || !local) return P2E_UDP_INVALID;
    struct sockaddr_in addr;
    AddressSize length = (AddressSize)sizeof addr;
    if (getsockname((NativeSocket)channel->descriptor, (struct sockaddr *)&addr, &length) != 0 ||
        length != (AddressSize)sizeof addr || addr.sin_family != AF_INET)
        return P2E_UDP_ERROR;
    *local = endpoint_from(&addr);
    return P2E_UDP_OK;
}

P2eUdpResult p2e_udp_send(const P2eUdpSocket *channel, const P2eUdpEndpoint *peer,
                         const void *data, size_t length)
{
    if (!channel || !channel->open || !peer || !peer->port || !data || !length) return P2E_UDP_INVALID;
    if (length > P2E_NET_MAX_BYTES) return P2E_UDP_TOO_LARGE;
    const struct sockaddr_in addr = native_address(peer);
    const TransferSize sent = sendto((NativeSocket)channel->descriptor, (const char *)data,
                                     (BufferSize)length, 0, (const struct sockaddr *)&addr, (AddressSize)sizeof addr);
    if (sent < 0) return transfer_error();
    return (size_t)sent == length ? P2E_UDP_OK : P2E_UDP_ERROR;
}

P2eUdpResult p2e_udp_receive(const P2eUdpSocket *channel, P2eUdpEndpoint *peer,
                            void *data, size_t capacity, size_t *length)
{
    if (!channel || !channel->open || !peer || !data || !length) return P2E_UDP_INVALID;
    struct sockaddr_in from;
    AddressSize from_length = (AddressSize)sizeof from;
    char bytes[P2E_NET_MAX_BYTES + 1u];
    const TransferSize read = recvfrom((NativeSocket)channel->descriptor, bytes, (BufferSize)sizeof bytes, 0,
                                      (struct sockaddr *)&from, &from_length);
    if (read < 0) return transfer_error();
    if (read > (TransferSize)P2E_NET_MAX_BYTES) return P2E_UDP_TOO_LARGE;
    if (read == 0) return P2E_UDP_INVALID;
    if (from_length != (AddressSize)sizeof from || from.sin_family != AF_INET) return P2E_UDP_ERROR;
    *length = (size_t)read;
    if (*length > capacity) return P2E_UDP_SHORT_BUFFER;
    memcpy(data, bytes, *length);
    *peer = endpoint_from(&from);
    return P2E_UDP_OK;
}
