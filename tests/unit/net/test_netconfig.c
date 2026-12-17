/* NETWORK.CFG parsing (p2e/netconfig.h). */
#include <stdio.h>
#include <string.h>

#include "p2e/netconfig.h"

static int failures;

#define CHECK(condition)                                                    \
    do {                                                                    \
        if (!(condition)) {                                                 \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                     \
        }                                                                   \
    } while (0)

static int parse(P2eNetConfig *c, const char *text, char *error)
{
    return p2e_netconfig_parse(c, text, strlen(text), error);
}

/* Refused, with a message that has `says`, and nothing written. */
static void refused(const char *text, const char *says, int line)
{
    P2eNetConfig c, before;
    char error[P2E_NETCONFIG_ERROR] = "";
    memset(&c, 0x5a, sizeof c);
    before = c;
    if (parse(&c, text, error) || !strstr(error, says) || memcmp(&c, &before, sizeof c)) {
        fprintf(stderr, "test_netconfig.c:%d: \"%s\" gave \"%s\"\n", line, text, error);
        ++failures;
    }
}
#define REFUSED(text, says) refused(text, says, __LINE__)

int main(void)
{
    P2eNetConfig c;
    char error[P2E_NETCONFIG_ERROR];

    CHECK(parse(&c, "server=192.168.1.10\n", error));
    CHECK(c.server.address[0] == 192 && c.server.address[3] == 10 && c.server.port == P2E_NETCONFIG_PORT);
    CHECK(c.dhcp && !c.actor && !c.address[0] && !c.netmask[0] && !c.gateway[0]);

    /* Windows line ends, a byte order mark, spaces, comments, no last newline. */
    CHECK(parse(&c, "\xef\xbb\xbf# settings\r\n\r\n  server = 10.0.0.2  # the desktop\r\n\tport=5\r\nip=dhcp", error));
    CHECK(c.server.address[0] == 10 && c.server.address[3] == 2 && c.server.port == 5 && c.dhcp);

    CHECK(parse(&c, "server=192.168.1.10\nip=192.168.1.50\nnetmask=255.255.254.0\ngateway=192.168.1.1\n"
                    "port=65535\nactor=A11e4a0000000002\n",
                error));
    CHECK(!c.dhcp && c.address[3] == 50 && c.netmask[2] == 254 && c.gateway[3] == 1 && c.server.port == 65535);
    CHECK(c.actor == UINT64_C(0xa11e4a0000000002));
    CHECK(parse(&c, "ip=10.1.1.2\nnetmask=255.0.0.0\nserver=10.1.1.1\n", error) && !c.gateway[0]);

    REFUSED("", "no server=");
    REFUSED("# server=1.2.3.4\nport=1\n", "no server=");
    REFUSED("server=\n", "line 1: set server");
    REFUSED("port=1\nserver=server.local\n", "line 2: server is not");
    REFUSED("server=1.2.3\n", "server is not");
    REFUSED("server=1.2.3.4.5\n", "server is not");
    REFUSED("server=1.2.3.256\n", "server is not");
    REFUSED("server=1.2..4\n", "server is not");
    REFUSED("server=1.2.3.\n", "server is not");
    REFUSED("server=0.0.0.0\n", "server is not");
    REFUSED("server=255.255.255.255\n", "server is not");
    REFUSED("server=224.0.0.1\n", "server is not");
    REFUSED("server=127.0.0.1\n", "server is not"); /* the console's own */
    REFUSED("server=1.2.3.4\nport=0\n", "line 2: port");
    REFUSED("server=1.2.3.4\nport=65536\n", "port is");
    REFUSED("server=1.2.3.4\nport=47800x\n", "port is");
    REFUSED("server=1.2.3.4\nport=-1\n", "port is");
    REFUSED("server=1.2.3.4\nport=99999999999999999999\n", "port is");
    REFUSED("server=1.2.3.4\nip=auto\n", "ip is dhcp");
    REFUSED("server=1.2.3.4\nip=DHCP\n", "ip is dhcp");
    REFUSED("server=1.2.3.4\nip=1.2.3.5\n", "line 2: a fixed ip needs netmask=");
    REFUSED("server=1.2.3.4\nip=1.2.3.5\nnetmask=255.0.255.0\n", "line 3: netmask");
    REFUSED("server=1.2.3.4\nip=1.2.3.5\nnetmask=0.0.0.0\n", "netmask");
    REFUSED("server=1.2.3.4\nnetmask=255.255.255.0\n", "needs a fixed ip=");
    REFUSED("server=1.2.3.4\ngateway=1.2.3.1\n", "line 2: needs a fixed ip=");
    REFUSED("server=1.2.3.4\nactor=0\n", "actor");
    REFUSED("server=1.2.3.4\nactor3=0\n", "actor");
    REFUSED("server=1.2.3.4\nactor4=1\nactor4=1\n", "line 3");
    REFUSED("server=1.2.3.4\nactor=123456789abcdef01\n", "actor");
    REFUSED("server=1.2.3.4\nactor=xyz\n", "actor");
    REFUSED("server=1.2.3.4\nserver=1.2.3.4\n", "line 2: set twice");
    REFUSED("server=1.2.3.4\nserver_port=1\n", "unknown setting");
    REFUSED("server 1.2.3.4\n", "expected key=value");
    REFUSED("=1.2.3.4\n", "unknown setting");

    /* Bytes a text file does not have, and a file too large. */
    {
        static const char zero[] = "server=1.2.3.4\n\0port=1\n";
        static char big[P2E_NETCONFIG_BYTES + 2];
        CHECK(!p2e_netconfig_parse(&c, zero, sizeof zero - 1, error) && strstr(error, "plain text"));
        memset(big, '#', sizeof big - 1);
        CHECK(!p2e_netconfig_parse(&c, big, sizeof big - 1, error) && strstr(error, "1024"));
        memcpy(big, "server=1.2.3.4\n", 15);
        CHECK(p2e_netconfig_parse(&c, big, P2E_NETCONFIG_BYTES, error));
        CHECK(!p2e_netconfig_parse(&c, NULL, 1, error));
        CHECK(!p2e_netconfig_parse(&c, NULL, 0, error) && strstr(error, "no server="));
    }

    if (failures) fprintf(stderr, "%d checks failed\n", failures);
    return failures != 0;
}
