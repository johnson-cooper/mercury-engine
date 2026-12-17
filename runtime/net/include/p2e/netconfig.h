/* NETWORK.CFG, the player's network settings beside GAME.PAK. Plain text, one
 * "key=value" a line, "#" starts a comment:
 *
 *   server=192.168.1.10     required: the dedicated server's IPv4 address
 *   port=47800              its port (the default)
 *   ip=dhcp                 the default, or a fixed address:
 *   ip=192.168.1.50
 *   netmask=255.255.255.0   required with a fixed address
 *   gateway=192.168.1.1     optional with a fixed address
 *   actor=a11e4a0000000002  optional: the second player's entity ID, hex
 *   actor3=a11e4a0000000003 optional: the third's
 *   actor4=a11e4a0000000004 optional: the fourth's
 *
 * No I/O: the caller reads the file. */
#ifndef P2E_NETCONFIG_H
#define P2E_NETCONFIG_H

#include <stddef.h>
#include <stdint.h>

#include "p2e/udp.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_NETCONFIG_FILE "NETWORK.CFG"
#define P2E_NETCONFIG_BYTES 1024u /* the largest file read */
#define P2E_NETCONFIG_PORT 47800u
#define P2E_NETCONFIG_ERROR 64u

typedef struct P2eNetConfig {
    P2eUdpEndpoint server;
    uint8_t dhcp;
    uint8_t address[4], netmask[4], gateway[4]; /* zero with DHCP */
    uint64_t actor, actor3, actor4;             /* 0: the arena template's */
} P2eNetConfig;

/* Returns 1 and fills *config, or 0 with a short message naming the line.
 * *config is written only on success. Any unknown or repeated key, a bad
 * value, a NUL byte or a file over P2E_NETCONFIG_BYTES fails. */
int p2e_netconfig_parse(P2eNetConfig *config, const char *text, size_t length,
                        char error[P2E_NETCONFIG_ERROR]);

#ifdef __cplusplus
}
#endif
#endif
