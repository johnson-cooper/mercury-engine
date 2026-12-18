#include "p2e/srvconfig.h"

#include <stdio.h>
#include <string.h>

static const char *const names[P2E_SRV_KEYS] = {
    "address", "port", "players", "min_players", "rotation", "score_limit", "time_limit", "ready",
    "countdown", "results", "join_wait", "stats", "rejoin", "log", "log_bytes", "pak", "ai", "grace"};

static int blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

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

/* A path as plain data: no control characters and none a shell gives meaning
 * to, and it cannot look like an option. The backslash stays: it separates the
 * folders of a Windows path, and nothing here hands the path to a shell. */
static int path(const char *text, size_t length, char out[P2E_SRV_PATH])
{
    size_t i;
    if (!length || length >= P2E_SRV_PATH || text[0] == '-') return 0;
    for (i = 0; i < length; ++i) {
        const unsigned char c = (unsigned char)text[i];
        if (c < 0x20 || c == 0x7f || strchr("\"'|;&<>$`*?!^%", c)) return 0;
    }
    memcpy(out, text, length);
    out[length] = 0;
    return 1;
}

static int rotation(const char *text, size_t length, P2eSrvConfig *c)
{
    size_t at = 0;
    unsigned n = 0;
    if (!length) return 0;
    for (;;) {
        size_t end = at, from = at, to;
        uint32_t value;
        while (end < length && text[end] != ',') ++end;
        to = end;
        while (from < to && blank(text[from])) ++from;
        while (to > from && blank(text[to - 1])) --to;
        if (n == P2E_SRV_ROTATION || !number(text + from, to - from, 64, &value) || !value) return 0;
        c->rotation[n++] = (uint8_t)value;
        if (end == length) break;
        at = end + 1;
    }
    c->rotation_count = (uint8_t)n;
    return 1;
}

static int fail(char *error, unsigned line, const char *what)
{
    if (line) snprintf(error, P2E_SRVCONFIG_ERROR, "line %u: %s", line, what);
    else snprintf(error, P2E_SRVCONFIG_ERROR, "%s", what);
    return 0;
}

static const char *apply(P2eSrvConfig *c, int key, const char *v, size_t length)
{
    uint32_t n = 0;
    switch (key) {
    case P2E_SRV_ADDRESS:
        if (!address(v, length, c->address)) return "address is an IPv4 address";
        break;
    case P2E_SRV_PORT:
        if (!number(v, length, 65535, &n)) return "port is 0 to 65535";
        c->port = (uint16_t)n;
        break;
    case P2E_SRV_PLAYERS:
        if (!number(v, length, 4, &n) || !n) return "players is 1 to 4";
        c->players = (uint8_t)n;
        break;
    case P2E_SRV_MIN_PLAYERS:
        if (!number(v, length, 4, &n) || !n) return "min_players is 1 to 4";
        c->min_players = (uint8_t)n;
        break;
    case P2E_SRV_ROTATION_KEY:
        if (!rotation(v, length, c)) return "rotation is 1 to 8 scene numbers, 1 to 64, with commas";
        break;
    case P2E_SRV_SCORE_LIMIT:
        if (!number(v, length, 99, &n) || !n) return "score_limit is 1 to 99";
        c->score_limit = (uint16_t)n;
        break;
    case P2E_SRV_TIME_LIMIT:
        if (!number(v, length, 3600, &c->time_limit_s)) return "time_limit is 0 to 3600 seconds";
        break;
    case P2E_SRV_READY:
        if ((length == 3 && !memcmp(v, "yes", 3)) || (length == 2 && !memcmp(v, "on", 2)) ||
            (length == 1 && v[0] == '1')) c->ready = 1;
        else if ((length == 2 && !memcmp(v, "no", 2)) || (length == 3 && !memcmp(v, "off", 3)) ||
                 (length == 1 && v[0] == '0')) c->ready = 0;
        else return "ready is yes or no";
        break;
    case P2E_SRV_COUNTDOWN:
        if (!number(v, length, 3600, &c->countdown_s) || !c->countdown_s) return "countdown is 1 to 3600 seconds";
        break;
    case P2E_SRV_RESULTS:
        if (!number(v, length, 3600, &c->results_s) || !c->results_s) return "results is 1 to 3600 seconds";
        break;
    case P2E_SRV_JOIN_WAIT:
        if (!number(v, length, 3600, &c->join_wait_s)) return "join_wait is 0 to 3600 seconds";
        break;
    case P2E_SRV_STATS:
        if (!number(v, length, 3600, &c->stats_s)) return "stats is 0 to 3600 seconds";
        break;
    case P2E_SRV_REJOIN:
        if (!number(v, length, 3600, &c->rejoin_s) || c->rejoin_s < 3) return "rejoin is 3 to 3600 seconds";
        break;
    case P2E_SRV_LOG:
        if (!path(v, length, c->log)) return "log is a plain path under 256 characters";
        break;
    case P2E_SRV_LOG_BYTES:
        if (!number(v, length, 67108864u, &c->log_bytes) || c->log_bytes < 4096u)
            return "log_bytes is 4096 to 67108864";
        break;
    case P2E_SRV_AI:
        if (!number(v, length, 3, &n)) return "ai is 0 to 3";
        c->ai = (uint8_t)n;
        break;
    case P2E_SRV_GRACE:
        if (!number(v, length, 600, &n) || !n) return "grace is 1 to 600 seconds";
        c->grace_s = (uint16_t)n;
        break;
    default:
        if (!path(v, length, c->pak)) return "pak is a plain path under 256 characters";
        break;
    }
    return NULL;
}

int p2e_srvconfig_parse(P2eSrvConfig *out, const char *text, size_t length, char error[P2E_SRVCONFIG_ERROR])
{
    P2eSrvConfig config;
    unsigned line = 0, where[P2E_SRV_KEYS] = {0};
    size_t at = 0;
    if (!out || !error || (!text && length)) return 0;
    if (length > P2E_SRVCONFIG_BYTES) return fail(error, 0, "the file is over 4096 bytes");
    if (length && memchr(text, '\0', length)) return fail(error, 0, "the file is not plain text");
    memset(&config, 0, sizeof config);
    config.address[0] = 127;
    config.address[3] = 1;
    config.port = 47800;
    config.players = 2;
    config.countdown_s = 5;
    config.results_s = 10;
    config.stats_s = 10;
    config.rejoin_s = 15;
    config.log_bytes = 1048576u;
    config.grace_s = 20;
    if (length >= 3 && !memcmp(text, "\xef\xbb\xbf", 3)) at = 3;
    while (at < length) {
        size_t end = at, from = at, to, equals;
        int key;
        const char *reason;
        ++line;
        while (end < length && text[end] != '\n') ++end;
        for (to = from; to < end && text[to] != '#'; ++to) {}
        at = end + 1;
        while (from < to && blank(text[from])) ++from;
        while (to > from && blank(text[to - 1])) --to;
        if (from == to) continue;
        for (equals = from; equals < to && text[equals] != '='; ++equals) {}
        if (equals == to) return fail(error, line, "expected key=value");
        {
            size_t name = equals, value = equals + 1;
            char what[P2E_SRVCONFIG_ERROR];
            while (name > from && blank(text[name - 1])) --name;
            while (value < to && blank(text[value])) ++value;
            for (key = 0; key < P2E_SRV_KEYS; ++key)
                if (strlen(names[key]) == name - from && !memcmp(names[key], text + from, name - from)) break;
            if (key == P2E_SRV_KEYS) return fail(error, line, "unknown setting");
            if (config.set & (1u << key)) {
                snprintf(what, sizeof what, "%s is set twice", names[key]);
                return fail(error, line, what);
            }
            config.set |= 1u << key;
            where[key] = line;
            reason = apply(&config, key, text + value, to - value);
            if (reason) return fail(error, line, reason);
        }
    }
    if (config.min_players > config.players)
        return fail(error, where[P2E_SRV_MIN_PLAYERS], "min_players is more than players");
    /* Alone, `ai` is checked by the server against the seats it ends up with; a file that gives both is checked here. */
    if ((config.set & (1u << P2E_SRV_AI)) && (config.set & (1u << P2E_SRV_PLAYERS)) && config.players + config.ai > 4)
        return fail(error, where[P2E_SRV_AI], "players and ai together are at most 4");
    *out = config;
    return 1;
}
