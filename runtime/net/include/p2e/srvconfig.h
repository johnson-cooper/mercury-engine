/* The dedicated server's configuration file: what a deployment sets instead of
 * a long command line. Plain text, one "key=value" a line, "#" starts a
 * comment, at most 4096 bytes, parsed with bounds as p2e/netconfig.h is. The
 * command line still wins: a caller applies the file first and the options
 * after. No I/O here; the host reads the file named on its own command line.
 *
 *   address=127.0.0.1     IPv4 to listen on             port=47800   0 is any
 *   players=2             seats, 1 to 4                  min_players=  to start (default: players)
 *   rotation=1,2          scene numbers (1 is the PAK's first scene), at most 8
 *   score_limit=5         1 to 99; default the game's   time_limit=0  seconds of play, 0 none
 *   ready=no              yes: everyone presses ready    countdown=5   seconds
 *   results=10            seconds of results             join_wait=0   seconds, for the rest
 *   stats=10              seconds between log summaries, 0 none
 *   rejoin=15             seconds a silent player keeps a seat (3 to 3600)
 *   log=path              the server's log file          log_bytes=1048576  its cap
 *   pak=GAME.PAK          the cooked game
 *   ai=0                  computer cars to fill empty seats, 0 to 3 (racing; players + ai is at most 4, checked by the server)
 *   grace=20              seconds the rest of a race have after the first finish, 1 to 600 (racing)
 *
 * Values are data only: a path is never run, and a value with a character that
 * a shell or a file system treats specially ("|;&<>$`) is refused. */
#ifndef P2E_SRVCONFIG_H
#define P2E_SRVCONFIG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_SRVCONFIG_BYTES 4096u /* the largest file read */
#define P2E_SRVCONFIG_ERROR 96u
#define P2E_SRV_PATH 256u
#define P2E_SRV_ROTATION 8u

enum {
    P2E_SRV_ADDRESS, P2E_SRV_PORT, P2E_SRV_PLAYERS, P2E_SRV_MIN_PLAYERS, P2E_SRV_ROTATION_KEY,
    P2E_SRV_SCORE_LIMIT, P2E_SRV_TIME_LIMIT, P2E_SRV_READY, P2E_SRV_COUNTDOWN, P2E_SRV_RESULTS,
    P2E_SRV_JOIN_WAIT, P2E_SRV_STATS, P2E_SRV_REJOIN, P2E_SRV_LOG, P2E_SRV_LOG_BYTES, P2E_SRV_PAK,
    P2E_SRV_AI, P2E_SRV_GRACE, P2E_SRV_KEYS
};

typedef struct P2eSrvConfig {
    uint32_t set; /* a bit per key the file gave */
    uint8_t address[4];
    uint16_t port;
    uint8_t players, min_players; /* min_players 0: every seat */
    uint8_t ai;                   /* computer cars (racing) */
    uint16_t grace_s;             /* seconds after the first finish (racing) */
    uint8_t rotation_count;       /* 0: the PAK's startup scene alone */
    uint8_t rotation[P2E_SRV_ROTATION]; /* scene numbers, 1 based */
    uint8_t ready;
    uint16_t score_limit; /* 0: the game's own */
    uint32_t time_limit_s, countdown_s, results_s, join_wait_s, stats_s, rejoin_s, log_bytes;
    char log[P2E_SRV_PATH], pak[P2E_SRV_PATH];
} P2eSrvConfig;

/* Returns 1 and fills *config (defaults for keys not given), or 0 with a
 * message that names the line. *config is written only on success. An unknown
 * or repeated key, a bad value, a NUL byte or a file over P2E_SRVCONFIG_BYTES
 * fails. */
int p2e_srvconfig_parse(P2eSrvConfig *config, const char *text, size_t length, char error[P2E_SRVCONFIG_ERROR]);

#ifdef __cplusplus
}
#endif
#endif
