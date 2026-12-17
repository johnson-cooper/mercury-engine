#include "p2e/netconfig.h"

#include <stdio.h>
#include <string.h>

enum { K_SERVER, K_PORT, K_IP, K_NETMASK, K_GATEWAY, K_ACTOR, K_ACTOR3, K_ACTOR4, KEYS };
static const char *const names[KEYS] = {"server", "port", "ip", "netmask", "gateway", "actor", "actor3", "actor4"};

static int blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

/* A decimal number of at most `most`, the whole of [text, text + length). */
static int number(const char *text, size_t length, uint32_t most, uint32_t *value)
{
    uint32_t total = 0;
    size_t i;
    if (!length || length > 9) return 0;
    for (i = 0; i < length; ++i) {
        if (text[i] < '0' || text[i] > '9') return 0;
        total = total * 10u + (uint32_t)(text[i] - '0');
    }
    if (total > most) return 0;
    *value = total;
    return 1;
}

/* Four numbers and three dots, nothing else. */
static int address(const char *text, size_t length, uint8_t out[4])
{
    size_t at = 0;
    unsigned i;
    for (i = 0; i < 4; ++i) {
        size_t end = at;
        uint32_t value;
        while (end < length && text[end] != '.') ++end;
        if (!number(text + at, end - at, 255, &value) || (i < 3) != (end < length)) return 0;
        out[i] = (uint8_t)value;
        at = end + 1;
    }
    return 1;
}

/* 0.x, multicast and above, and the loopback net are no console's address. */
static int usable(const uint8_t a[4]) { return a[0] && a[0] < 224 && a[0] != 127; }

static int actor_id(const char *text, size_t length, uint64_t *value)
{
    uint64_t total = 0;
    size_t i;
    if (!length || length > 16) return 0;
    for (i = 0; i < length; ++i) {
        const char c = text[i];
        unsigned digit;
        if (c >= '0' && c <= '9') digit = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') digit = (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') digit = (unsigned)(c - 'A' + 10);
        else return 0;
        total = total * 16u + digit;
    }
    if (!total) return 0;
    *value = total;
    return 1;
}

static int fail(char *error, unsigned line, const char *what)
{
    if (line) snprintf(error, P2E_NETCONFIG_ERROR, "line %u: %s", line, what);
    else snprintf(error, P2E_NETCONFIG_ERROR, "%s", what);
    return 0;
}

/* One key and value into the settings; a reason when the value is refused. */
static const char *apply(P2eNetConfig *config, int key, const char *value, size_t length)
{
    uint32_t n = 0;
    switch (key) {
    case K_SERVER:
        if (!length) return "set server to the server's address";
        if (!address(value, length, config->server.address) || !usable(config->server.address))
            return "server is not an IPv4 address";
        break;
    case K_PORT:
        if (!number(value, length, 65535, &n) || !n) return "port is 1 to 65535";
        config->server.port = (uint16_t)n;
        break;
    case K_IP:
        if (length == 4 && !memcmp(value, "dhcp", 4)) break;
        if (!address(value, length, config->address) || !usable(config->address))
            return "ip is dhcp or an IPv4 address";
        config->dhcp = 0;
        break;
    case K_NETMASK:
        if (!address(value, length, config->netmask)) return "netmask is not an IPv4 mask";
        n = (uint32_t)config->netmask[0] << 24 | (uint32_t)config->netmask[1] << 16 |
            (uint32_t)config->netmask[2] << 8 | config->netmask[3];
        /* Ones, then zeros. */
        if (!n || (~n & (~n + 1u))) return "netmask is not an IPv4 mask";
        break;
    case K_GATEWAY:
        if (!address(value, length, config->gateway)) return "gateway is not an IPv4 address";
        break;
    default:
        if (!actor_id(value, length, key == K_ACTOR ? &config->actor : key == K_ACTOR3 ? &config->actor3
                                                                                   : &config->actor4))
            return "actor is an entity ID in hex";
        break;
    }
    return NULL;
}

int p2e_netconfig_parse(P2eNetConfig *out, const char *text, size_t length, char error[P2E_NETCONFIG_ERROR])
{
    P2eNetConfig config;
    unsigned line = 0, seen = 0, where[KEYS] = {0};
    size_t at = 0;
    if (!out || !error || (!text && length)) return 0;
    if (length > P2E_NETCONFIG_BYTES) return fail(error, 0, "the file is over 1024 bytes");
    if (length && memchr(text, '\0', length)) return fail(error, 0, "the file is not plain text");
    memset(&config, 0, sizeof config);
    config.dhcp = 1;
    config.server.port = P2E_NETCONFIG_PORT;
    if (length >= 3 && !memcmp(text, "\xef\xbb\xbf", 3)) at = 3;
    while (at < length) {
        size_t end = at, from, to, equals;
        int key;
        const char *reason;
        ++line;
        while (end < length && text[end] != '\n') ++end;
        from = at;
        for (to = from; to < end && text[to] != '#'; ++to) {}
        at = end + 1;
        while (from < to && blank(text[from])) ++from;
        while (to > from && blank(text[to - 1])) --to;
        if (from == to) continue;
        for (equals = from; equals < to && text[equals] != '='; ++equals) {}
        if (equals == to) return fail(error, line, "expected key=value");
        {
            size_t name = equals, value = equals + 1;
            while (name > from && blank(text[name - 1])) --name;
            while (value < to && blank(text[value])) ++value;
            for (key = 0; key < KEYS; ++key)
                if (strlen(names[key]) == name - from && !memcmp(names[key], text + from, name - from)) break;
            if (key == KEYS) return fail(error, line, "unknown setting");
            if (seen & (1u << key)) return fail(error, line, "set twice");
            seen |= 1u << key;
            where[key] = line;
            reason = apply(&config, key, text + value, to - value);
            if (reason) return fail(error, line, reason);
        }
    }
    if (!(seen & (1u << K_SERVER))) return fail(error, 0, "there is no server= line");
    if (!config.dhcp && !(seen & (1u << K_NETMASK)))
        return fail(error, where[K_IP], "a fixed ip needs netmask=");
    if (config.dhcp && (seen & (1u << K_NETMASK | 1u << K_GATEWAY)))
        return fail(error, where[seen & (1u << K_NETMASK) ? K_NETMASK : K_GATEWAY], "needs a fixed ip=");
    *out = config;
    return 1;
}
