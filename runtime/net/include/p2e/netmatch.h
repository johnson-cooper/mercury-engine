/* The life of a hosted match, owned by the server and independent of a game's
 * rules: waiting for players, a ready check, a countdown, play, results, and
 * the next map of a rotation. A small bounded state machine in ticks (one call
 * per 1/60 s): no clocks, sockets, files or allocation, and one caller. A game
 * tells it who is seated, which seats hold the ready button and whether its
 * own rules have ended the match; it answers with what to do (events) and what
 * every client may be told (P2eNetMatchInfo, carried by WORLD_SNAPSHOT).
 *
 * Seats are the server's slots 0 to seats-1. A seat is "seated" while a client
 * holds its session. Nothing here trusts a client: ready is the rising edge of
 * a button in a seated seat during the ready check, and nothing else a client
 * sends reaches the machine. */
#ifndef P2E_NETMATCH_H
#define P2E_NETMATCH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_NETMATCH_HZ 60u
#define P2E_NETMATCH_SEATS 4u
#define P2E_NETMATCH_MAPS 8u                          /* longest rotation */
#define P2E_NETMATCH_MAX_TICKS (3600u * P2E_NETMATCH_HZ) /* any one wait or limit: an hour */

typedef enum P2eNetMatchState {
    P2E_NETMATCH_WAITING,   /* not enough players, or waiting for the rest to join */
    P2E_NETMATCH_READY,     /* the ready check: everyone seated presses ready */
    P2E_NETMATCH_COUNTDOWN, /* all set; play starts when it ends */
    P2E_NETMATCH_PLAYING,
    P2E_NETMATCH_RESULTS,   /* the match is over; the next starts when this ends */
    P2E_NETMATCH_STATES
} P2eNetMatchState;

/* What p2e_netmatch_tick asks the game to do, as bits. */
enum {
    P2E_NETMATCH_LOAD_MAP = 1u,  /* enter map `map` of the rotation now: a fresh world with zero scores */
    P2E_NETMATCH_BEGIN = 2u,     /* play starts: from this tick the world is stepped */
    P2E_NETMATCH_FINISH = 4u,    /* play ended this tick; scores are final */
    P2E_NETMATCH_TIME_UP = 8u,   /* with FINISH: the time limit ended it, so the game names the leader */
    P2E_NETMATCH_CANCELLED = 16u, /* a countdown was stopped */
    P2E_NETMATCH_ABANDONED = 32u  /* with LOAD_MAP: everyone left during play */
};

typedef struct P2eNetMatchConfig {
    uint8_t seats;          /* 1 to P2E_NETMATCH_SEATS */
    uint8_t min_players;    /* seated needed to start; 0 means every seat */
    uint8_t ready_required; /* 0: the countdown starts by itself */
    uint8_t maps;           /* rotation length, 1 to P2E_NETMATCH_MAPS; one repeats */
    uint32_t join_ticks;    /* with min_players seated, wait this long for the rest; 0 does not wait */
    uint32_t countdown_ticks; /* 1 or more */
    uint32_t results_ticks;   /* 1 or more */
    uint32_t limit_ticks;     /* of play; 0 is no time limit */
} P2eNetMatchConfig;

/* What a client is told. */
typedef struct P2eNetMatchInfo {
    uint8_t state;   /* P2eNetMatchState */
    uint8_t seated;  /* a bit per seat */
    uint8_t ready;   /* a bit per seat; meaningful in READY */
    uint8_t seats;   /* how many the server has, 1 to 4 (0: not told) */
    uint16_t seconds; /* left in COUNTDOWN and RESULTS, and in PLAYING with a limit: rounded up; else 0 */
} P2eNetMatchInfo;

typedef struct P2eNetMatch {
    P2eNetMatchConfig config;
    uint8_t state, seated, ready, held; /* held: the ready button, last tick */
    uint8_t locked;                     /* seated when the countdown began */
    uint8_t map;                        /* of the rotation: the current match's, or the next */
    uint32_t left;                      /* ticks to the end of this state, where it has a clock */
    uint32_t waited;                    /* WAITING: ticks with min_players seated */
    uint32_t number;                    /* matches begun */
    /* Counts for the log. */
    uint32_t finished, timed_out, cancelled, abandoned;
} P2eNetMatch;

/* 1, or 0 for a configuration outside the bounds above (*match is untouched).
 * The first map is loaded by the game at start: map 0. */
int p2e_netmatch_init(P2eNetMatch *match, const P2eNetMatchConfig *config);
/* One tick. `seated` and `ready_held` are a bit per seat; bits past the seats
 * are ignored, and so is a ready button of a seat that is not seated.
 * `game_over` is the game's own end (a score limit reached). Returns events. */
unsigned p2e_netmatch_tick(P2eNetMatch *match, unsigned seated, unsigned ready_held, int game_over);
void p2e_netmatch_info(const P2eNetMatch *match, P2eNetMatchInfo *info);
const char *p2e_netmatch_state_name(unsigned state);
/* A line for a screen: what the player at `seat` is told, in capitals. Empty
 * while playing without a limit. Always NUL terminated within `size`. */
void p2e_netmatch_text(const P2eNetMatchInfo *info, unsigned seat, char *line, unsigned size);

#ifdef __cplusplus
}
#endif
#endif
