#ifndef P2E_UDP_H
#define P2E_UDP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct P2eUdpEndpoint {
    uint8_t address[4]; /* IPv4 octets in display order */
    uint16_t port;      /* host order */
} P2eUdpEndpoint;

/* Zero-initialize before first use. One caller owns the open socket and
 * serializes its operations. Treat these fields as implementation details. */
typedef struct P2eUdpSocket {
    uintptr_t descriptor;
    uint8_t open;
} P2eUdpSocket;

typedef enum P2eUdpResult {
    P2E_UDP_OK,
    P2E_UDP_WOULD_BLOCK,
    P2E_UDP_INVALID,
    P2E_UDP_TOO_LARGE,
    P2E_UDP_SHORT_BUFFER,
    P2E_UDP_UNREACHABLE,
    P2E_UDP_ERROR
} P2eUdpResult;

/* Port zero selects an ephemeral port. A zero address binds all interfaces. */
P2eUdpResult p2e_udp_open(P2eUdpSocket *socket, const P2eUdpEndpoint *local);
void p2e_udp_close(P2eUdpSocket *socket);
P2eUdpResult p2e_udp_local(const P2eUdpSocket *socket, P2eUdpEndpoint *local);

/* One send is one datagram of 1..P2E_NET_MAX_BYTES bytes. Never retry a short
 * send as a second datagram. WOULD_BLOCK means the caller can retry later. */
P2eUdpResult p2e_udp_send(const P2eUdpSocket *socket, const P2eUdpEndpoint *peer,
                         const void *data, size_t length);

/* Consumes at most one datagram. On SHORT_BUFFER, length reports the required
 * size and the datagram is discarded. On other failures outputs stay unchanged.
 * Empty and oversized datagrams are discarded before they can reach a codec. */
P2eUdpResult p2e_udp_receive(const P2eUdpSocket *socket, P2eUdpEndpoint *peer,
                            void *data, size_t capacity, size_t *length);

#ifdef __cplusplus
}
#endif
#endif
