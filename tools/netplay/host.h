/* What the two netplay programs share: clock, socket pump helpers, simulated
 * loss, loading and options. Host only; CMake builds it, PS2Build never does.
 * Each program includes this once. */
#ifndef P2E_NETPLAY_HOST_H
#define P2E_NETPLAY_HOST_H

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <timeapi.h>
#else
#include <signal.h>
#include <time.h>
#endif

#include "p2e/netarena.h"
#include "p2e/netgame.h"
#include "p2e/netparty.h"
#include "p2e/session.h"

#define NETPLAY_PORT 47800u
#define NETPLAY_DRAIN 256u      /* datagrams handled per loop, at most */
#define NETPLAY_CATCH_UP 5u     /* ticks run per loop, at most */
#define NETPLAY_TICK_US (1000000u / P2E_NETGAME_SIMULATION_HZ)
#define NETPLAY_EXIT_USAGE 2
#define NETPLAY_EXIT_SCENE 3    /* the client does not follow a scene change */

/* --- Time ------------------------------------------------------------------ */

static uint64_t host_us(void)
{
#ifdef _WIN32
    LARGE_INTEGER now, rate;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&now);
    return (uint64_t)(now.QuadPart / rate.QuadPart) * 1000000u +
           (uint64_t)(now.QuadPart % rate.QuadPart) * 1000000u / (uint64_t)rate.QuadPart;
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000u + (uint64_t)now.tv_nsec / 1000u;
#endif
}

static inline void host_begin(void)
{
#ifdef _WIN32
    timeBeginPeriod(1); /* or a 1 ms sleep lasts most of a tick */
#else
    signal(SIGPIPE, SIG_IGN); /* a reader of our output may leave first */
#endif
    setvbuf(stdout, NULL, _IONBF, 0);
}

static inline void host_sleep(void)
{
#ifdef _WIN32
    Sleep(1);
#else
    struct timespec nap = {0, 1000000};
    nanosleep(&nap, NULL);
#endif
}

/* --- Sending, with simulated loss ------------------------------------------ */

typedef struct Wire {
    P2eUdpSocket socket;
    uint64_t random;
    uint32_t loss; /* percent */
    uint32_t sent, lost, refused, received, bad;
    uint64_t sent_bytes, received_bytes; /* UDP payload, lost ones included */
} Wire;

static uint32_t wire_random(Wire *wire)
{
    uint64_t x = wire->random;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    wire->random = x;
    return (uint32_t)((x * UINT64_C(2685821657736338717)) >> 32);
}

/* A P2eNetSend. A simulated loss looks like a successful send. */
static int wire_send(void *context, const P2eUdpEndpoint *peer, const uint8_t *data, size_t length)
{
    Wire *wire = (Wire *)context;
    if (wire->loss && wire_random(wire) % 100u < wire->loss) {
        ++wire->lost;
    } else if (p2e_udp_send(&wire->socket, peer, data, length) != P2E_UDP_OK) {
        ++wire->refused;
        return 0;
    }
    ++wire->sent;
    wire->sent_bytes += length;
    return 1;
}

/* 1: a datagram; 0: nothing now; -1: one was discarded or failed. */
static int wire_receive(Wire *wire, P2eUdpEndpoint *peer, uint8_t *data, size_t *length)
{
    P2eUdpResult result = p2e_udp_receive(&wire->socket, peer, data, P2E_NET_MAX_BYTES, length);
    if (result == P2E_UDP_WOULD_BLOCK) return 0;
    if (result != P2E_UDP_OK) {
        ++wire->bad; /* includes Windows reporting a peer that has gone */
        return -1;
    }
    ++wire->received;
    wire->received_bytes += *length;
    return 1;
}

/* --- Tick times ------------------------------------------------------------ */

/* A histogram by the microsecond, fixed in size; longer times share the last
 * bin, and the longest is kept apart. */
#define TIME_BINS 20000u

typedef struct Times {
    uint32_t bins[TIME_BINS];
    uint32_t count, worst;
} Times;

static inline void times_add(Times *t, uint64_t us)
{
    ++t->bins[us < TIME_BINS ? us : TIME_BINS - 1u];
    ++t->count;
    if (us > t->worst) t->worst = us > UINT32_MAX ? UINT32_MAX : (uint32_t)us;
}

/* The time that `percent` of those counted did not exceed. */
static inline uint32_t times_at(const Times *t, unsigned percent)
{
    const uint64_t wanted = ((uint64_t)t->count * percent + 99u) / 100u;
    uint64_t seen = 0;
    uint32_t i;
    for (i = 0; i < TIME_BINS; ++i) {
        seen += t->bins[i];
        if (seen && seen >= wanted) return i;
    }
    return 0;
}

static inline void times_write(FILE *out, const Times *t)
{
    fprintf(out, "tick us p50 %lu p95 %lu p99 %lu worst %lu over %lu ticks",
            (unsigned long)times_at(t, 50), (unsigned long)times_at(t, 95), (unsigned long)times_at(t, 99),
            (unsigned long)t->worst, (unsigned long)t->count);
}

/* --- Loading --------------------------------------------------------------- */

/* The whole PAK, allocated once at start and kept until exit. */
static int host_pak(P2ePak *pak, const char *path)
{
    FILE *file = fopen(path, "rb");
    uint8_t *bytes = NULL, *aligned;
    long size = -1;
    P2eResult result;
    if (file && fseek(file, 0, SEEK_END) == 0) size = ftell(file);
    if (size <= 0 || (unsigned long)size > P2E_MAX_FILE_BYTES || fseek(file, 0, SEEK_SET) != 0 ||
        !(bytes = (uint8_t *)malloc((size_t)size + P2E_ALIGN))) {
        fprintf(stderr, "error: cannot read %s\n", path);
        if (file) fclose(file);
        return 0;
    }
    aligned = bytes + (P2E_ALIGN - (uintptr_t)bytes % P2E_ALIGN) % P2E_ALIGN;
    if (fread(aligned, 1, (size_t)size, file) != (size_t)size) {
        fprintf(stderr, "error: cannot read %s\n", path);
        fclose(file);
        free(bytes);
        return 0;
    }
    fclose(file);
    result = p2e_pak_open(pak, aligned, (size_t)size);
    if (result != P2E_OK) {
        fprintf(stderr, "error: %s: %s\n", path, p2e_result_string(result));
        free(bytes);
        return 0;
    }
    return 1;
}

static void *host_arena(void)
{
    static uint8_t storage[P2E_ARENA_BYTES + P2E_ALIGN];
    return storage + (P2E_ALIGN - (uintptr_t)storage % P2E_ALIGN) % P2E_ALIGN;
}

/* --- Options --------------------------------------------------------------- */

typedef struct Options {
    const char *pak, *port_file, *result, *script, *pattern;
    P2eUdpEndpoint address;
    uint64_t actors[P2E_NETGAME_ACTOR_IDS], seed;
    uint32_t actor_count, ticks, loss, wait;
    uint32_t frames, pad; /* desktop only: pad is a one-based enumeration index */
    uint32_t players;     /* arena server only */
    uint32_t join;        /* arena and rpg servers: seconds to wait for players, 0 for ever */
    uint32_t after_result; /* arena and rpg servers: ticks to run on after the end, then stop */
    uint32_t check;        /* arena and rpg: write the state at every tick that divides by this */
    uint32_t stats;        /* arena and rpg servers: seconds between lines of counters */
    int rules;            /* rpg desktop: what its bot picks, 1 real time or 2 turns */
    const char *screenshot;
} Options;

static int parse_number(const char *text, int base, uint64_t most, uint64_t *value)
{
    char *end;
    unsigned long long parsed;
    if (!text || !*text || !strchr(base == 16 ? "0123456789abcdefABCDEF" : "0123456789", *text)) return 0;
    errno = 0;
    parsed = strtoull(text, &end, base);
    if (end == text || *end || errno == ERANGE || parsed > most) return 0;
    *value = parsed;
    return 1;
}

static int parse_address(const char *text, P2eUdpEndpoint *address)
{
    uint8_t octets[4];
    unsigned i;
    for (i = 0; i < 4; ++i) {
        unsigned value = 0;
        if (*text < '0' || *text > '9') return 0;
        do {
            value = value * 10u + (unsigned)(*text++ - '0');
            if (value > 255u) return 0;
        } while (*text >= '0' && *text <= '9');
        octets[i] = (uint8_t)value;
        if (*text != (i == 3 ? '\0' : '.')) return 0;
        ++text;
    }
    memcpy(address->address, octets, sizeof octets);
    return 1;
}

typedef enum NetplayProgram {
    NETPLAY_SERVER, NETPLAY_SCRIPTED, NETPLAY_DESKTOP, NETPLAY_ARENA_SERVER, NETPLAY_ARENA_DESKTOP,
    NETPLAY_RPG_SERVER, NETPLAY_RPG_DESKTOP
} NetplayProgram;

static int parse_options(Options *o, int argc, char **argv, NetplayProgram program)
{
    const int rpg = program == NETPLAY_RPG_SERVER || program == NETPLAY_RPG_DESKTOP;
    const int matches = program == NETPLAY_ARENA_SERVER || program == NETPLAY_RPG_SERVER;
    const int server = program == NETPLAY_SERVER || matches;
    const int desktop = program == NETPLAY_DESKTOP || program == NETPLAY_ARENA_DESKTOP ||
                        program == NETPLAY_RPG_DESKTOP;
    int i;
    memset(o, 0, sizeof *o);
    parse_address("127.0.0.1", &o->address);
    o->address.port = NETPLAY_PORT;
    o->seed = 1;
    o->wait = P2E_NETGAME_PLAYERS;
    o->players = 2;
    o->join = 30;
    o->rules = 1;
    o->pattern = program == NETPLAY_SCRIPTED ? "walk" : NULL;
    for (i = 1; i < argc; i += 2) {
        const char *name = argv[i], *value = i + 1 < argc ? argv[i + 1] : NULL;
        uint64_t number = 0;
        if (!value) return 0;
        if (!strcmp(name, "--pak")) o->pak = value;
        else if (!strcmp(name, "--port-file")) o->port_file = value;
        else if (!strcmp(name, "--result")) o->result = value;
        else if (!server && !strcmp(name, "--script")) o->script = value;
        else if (!server && !strcmp(name, "--pattern")) {
            if (strcmp(value, "idle") && (rpg || strcmp(value, "walk")) &&
                (program != NETPLAY_ARENA_DESKTOP || strcmp(value, "hunt")) &&
                (program != NETPLAY_RPG_DESKTOP || strcmp(value, "bot"))) return 0;
            o->pattern = value;
        } else if (program == NETPLAY_RPG_DESKTOP && !strcmp(name, "--rules")) {
            if (strcmp(value, "real") && strcmp(value, "turns")) return 0;
            o->rules = strcmp(value, "turns") ? 1 : 2;
        } else if (!strcmp(name, "--address")) {
            if (!parse_address(value, &o->address)) return 0;
        } else if (!strcmp(name, "--actor")) {
            if (o->actor_count == P2E_NETGAME_ACTOR_IDS ||
                !parse_number(value, 16, UINT64_MAX, &number) || !number) return 0;
            o->actors[o->actor_count++] = number;
        } else if (!strcmp(name, "--port")) {
            if (!parse_number(value, 10, 65535, &number)) return 0;
            o->address.port = (uint16_t)number;
        } else if (!strcmp(name, "--loss")) {
            if (!parse_number(value, 10, 100, &number)) return 0;
            o->loss = (uint32_t)number;
        } else if (!strcmp(name, "--seed")) {
            if (!parse_number(value, 10, UINT64_MAX, &o->seed)) return 0;
        } else if (!strcmp(name, "--ticks")) {
            if (!parse_number(value, 10, UINT32_C(0x7fffffff), &number)) return 0;
            o->ticks = (uint32_t)number;
        } else if (desktop && !strcmp(name, "--frames")) {
            if (!parse_number(value, 10, UINT32_MAX, &number) || !number) return 0;
            o->frames = (uint32_t)number;
        } else if (desktop && !strcmp(name, "--pad")) {
            if (!parse_number(value, 10, INT32_MAX, &number) || !number) return 0;
            o->pad = (uint32_t)number;
        } else if (desktop && !strcmp(name, "--screenshot")) {
            o->screenshot = value;
        } else if (program == NETPLAY_SERVER && !strcmp(name, "--wait")) {
            if (!parse_number(value, 10, P2E_NETGAME_PLAYERS, &number)) return 0;
            o->wait = (uint32_t)number;
        } else if (program == NETPLAY_ARENA_SERVER && !strcmp(name, "--players")) {
            if (!parse_number(value, 10, P2E_ACTOR_SLOTS, &number) || !number) return 0;
            o->players = (uint32_t)number;
        } else if (matches && !strcmp(name, "--join")) {
            if (!parse_number(value, 10, 86400, &number)) return 0;
            o->join = (uint32_t)number;
        } else if (matches && !strcmp(name, "--check")) {
            if (!parse_number(value, 10, 86400, &number) || number % P2E_NETGAME_SNAPSHOT_TICKS) return 0;
            o->check = (uint32_t)number;
        } else if (matches && !strcmp(name, "--stats")) {
            if (!parse_number(value, 10, 86400, &number)) return 0;
            o->stats = (uint32_t)number;
        } else if (matches && !strcmp(name, "--after-result")) {
            if (!parse_number(value, 10, UINT32_C(0x7fffffff), &number) || !number) return 0;
            o->after_result = (uint32_t)number;
        } else return 0;
    }
    if (desktop && o->pad && (o->script || o->pattern)) return 0;
    if ((program == NETPLAY_ARENA_SERVER || program == NETPLAY_ARENA_DESKTOP) && !o->actor_count)
        o->actors[o->actor_count++] = P2E_NETARENA_TEMPLATE_GUEST;
    if (rpg && !o->actor_count) o->actors[o->actor_count++] = P2E_NETPARTY_TEMPLATE_GUEST;
    return o->pak && o->actor_count;
}

/* For P2eNetServer.secret: something else in every run. */
static inline uint64_t host_secret(void)
{
    static uint64_t here;
    return (host_us() ^ (uint64_t)(uintptr_t)&here) * UINT64_C(0x9e3779b97f4a7c15);
}

static void wire_seed(Wire *wire, const Options *o, uint64_t salt)
{
    wire->loss = o->loss;
    wire->random = (o->seed ^ salt) * UINT64_C(0x9e3779b97f4a7c15);
    if (!wire->random) wire->random = 1;
}

/* --- Output ---------------------------------------------------------------- */

/* The lines both programs end with; the loopback test compares them. */
static inline void write_state(FILE *out, uint32_t tick, const uint64_t *ids, int32_t position[P2E_NETGAME_PLAYERS][2])
{
    unsigned i;
    fprintf(out, "final tick %lu\n", (unsigned long)tick);
    for (i = 0; i < P2E_NETGAME_PLAYERS; ++i)
        fprintf(out, "actor %u %08lx%08lx x %ld y %ld\n", i, (unsigned long)(ids[i] >> 32),
                (unsigned long)(ids[i] & 0xffffffffu), (long)position[i][0], (long)position[i][1]);
}

/* Totals for the whole run; rates over play only, between the two marks. */
static inline void write_wire(FILE *out, const Wire *wire, const Wire *from, const Wire *to, uint64_t us)
{
    double seconds = us ? (double)us / 1e6 : 1.0;
    fprintf(out, "datagrams sent %lu lost %lu refused %lu received %lu bad %lu\n",
            (unsigned long)wire->sent, (unsigned long)wire->lost, (unsigned long)wire->refused,
            (unsigned long)wire->received, (unsigned long)wire->bad);
    fprintf(out, "payload bytes/s out %.0f in %.0f over %.1f s\n",
            (double)(to->sent_bytes - from->sent_bytes) / seconds,
            (double)(to->received_bytes - from->received_bytes) / seconds, seconds);
}

static int close_output(FILE *out, const char *path)
{
    int write_failed = ferror(out);
    if (fclose(out) == 0 && !write_failed) return 1;
    fprintf(stderr, "error: cannot finish writing %s\n", path);
    return 0;
}

/* Written beside the target and renamed, so a reader never sees half. */
static inline int write_port(const char *path, uint16_t port)
{
    char temporary[1024];
    FILE *file;
    int length = snprintf(temporary, sizeof temporary, "%s.tmp", path);
    if (length < 0 || (size_t)length >= sizeof temporary || !(file = fopen(temporary, "w"))) return 0;
    fprintf(file, "%u\n", (unsigned)port);
    if (!close_output(file, temporary)) return 0;
    remove(path);
    return rename(temporary, path) == 0;
}

#endif
