/* A network client as a player meets it: waiting for the adapter, the link and
 * an address, connecting, waiting for the other player, playing, and every way
 * that can fail. It drives the session (p2e/session.h) and a game's client
 * (p2e/netarena.h or p2e/netparty.h) through P2eNetPlayGame; the caller owns
 * the adapter, the address and the socket. No sockets, no clocks, no files and
 * no allocation; one caller. */
#ifndef P2E_NETPLAY_H
#define P2E_NETPLAY_H

#include "p2e/netgame.h"
#include "p2e/netmatch.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_NETPLAY_DRAIN 64u          /* datagrams taken in one frame, at most */
#define P2E_NETPLAY_ADDRESS_MS 15000u  /* then say that no address came */
#define P2E_NETPLAY_QUIET_MS 3000u     /* a server publishes at 15 Hz */
#define P2E_NETPLAY_KEEPALIVE_MS 1000u /* while there is no input to send */
#define P2E_NETPLAY_LINES 3u
#define P2E_NETPLAY_LINE 72u

/* What a client knows of the match lifecycle: the newest snapshot's block and
 * how many seats the server has. `seen` is 0 until a snapshot has told. */
typedef struct P2eNetMatchView {
    P2eNetMatchInfo info;
    uint8_t seats, seen;
} P2eNetMatchView;

typedef enum P2eNetPlayState {
    P2E_NETPLAY_STARTING,         /* the adapter is coming up */
    P2E_NETPLAY_NO_ADAPTER,       /* for good */
    P2E_NETPLAY_BAD_CONFIG,
    P2E_NETPLAY_NO_LINK,
    P2E_NETPLAY_ADDRESS,          /* waiting for one */
    P2E_NETPLAY_NO_ADDRESS,
    P2E_NETPLAY_CONNECTING,
    P2E_NETPLAY_NO_SERVER,        /* nothing answered */
    P2E_NETPLAY_REJECTED_CONTENT,
    P2E_NETPLAY_REJECTED_FULL,
    P2E_NETPLAY_WAITING,          /* for the other player */
    P2E_NETPLAY_PLAYING,
    P2E_NETPLAY_SERVER_GONE,      /* it was there; it may return */
    P2E_NETPLAY_SCENE_CHANGED,
    P2E_NETPLAY_STATES
} P2eNetPlayState;

typedef enum P2eNetPlayAdapter {
    P2E_NETPLAY_ADAPTER_STARTING, P2E_NETPLAY_ADAPTER_READY, P2E_NETPLAY_ADAPTER_FAILED
} P2eNetPlayAdapter;

typedef enum P2eNetPlayAddress {
    P2E_NETPLAY_ADDRESS_PENDING, P2E_NETPLAY_ADDRESS_READY, P2E_NETPLAY_ADDRESS_FAILED
} P2eNetPlayAddress;

/* What the caller knows about its network in this frame. */
typedef struct P2eNetPlayFacts {
    uint8_t adapter; /* P2eNetPlayAdapter */
    uint8_t link_up;
    uint8_t address; /* P2eNetPlayAddress */
} P2eNetPlayFacts;

typedef struct P2eNetPlayHost {
    void *context;
    /* Replace the socket with one on a new port, so that a server still holding
     * the last session does not take this one for it. 0 on failure. */
    int (*open)(void *context);
    void (*close)(void *context); /* or nothing open: unread datagrams are let go */
    P2eNetSend send;              /* nonblocking */
    /* One datagram without waiting: 1 taken, 0 none, -1 one was dropped. The
     * buffer holds P2E_NET_MAX_BYTES. */
    int (*receive)(void *context, P2eUdpEndpoint *peer, uint8_t *data, size_t *length);
} P2eNetPlayHost;

/* What p2e_netplay_retry asks the caller to do as well. */
enum { P2E_NETPLAY_READ_CONFIG = 1u, P2E_NETPLAY_RESTART_ADDRESS = 2u };

/* The game's client, as this needs it. p2e_netarena_playing and
 * p2e_netparty_playing fill it in. */
typedef struct P2eNetPlayGame {
    void *self;
    P2eWorld *world;
    const P2eNetGameClient *link; /* its status and whether a snapshot came */
    uint64_t fingerprint;
    const P2eNetMatchView *match; /* the lifecycle, or NULL for a game without one */
    /* Forget the last session. */
    void (*reset)(void *self);
    /* The seat this session was given. */
    void (*slot)(void *self, P2eWorld *world, unsigned slot);
    /* One datagram: what p2e_net_client_receive_world would return, with a
     * delivered snapshot already taken. */
    P2eNetAction (*receive)(void *self, P2eWorld *world, P2eNetClient *session, uint64_t now_ms,
                            const P2eUdpEndpoint *peer, const uint8_t *data, size_t length);
    /* Once per tick while the session stands. */
    void (*send)(void *self, P2eWorld *world, P2eNetClient *session, uint64_t now_ms,
                 const P2eNetInputSample *held, P2eNetSend send, void *context);
    /* Once per tick, after it. */
    void (*tick)(void *self, P2eWorld *world);
} P2eNetPlayGame;

typedef struct P2eNetPlay {
    P2eNetPlayHost host;
    P2eNetPlayGame game;
    P2eNetClient session;
    P2eUdpEndpoint server;
    uint64_t fingerprint, seed;
    uint64_t address_ms; /* since when one has been waited for; with `waiting` */
    uint64_t heard_ms, keepalive_ms;
    uint32_t attempts, datagrams, dropped; /* dropped by the host or the rules */
    uint8_t configured, waiting, in_session, joined, link_up, state;
} P2eNetPlay;

/* What `game` names outlives this. `seed` makes each run's session nonces its
 * own. */
void p2e_netplay_init(P2eNetPlay *play, const P2eNetPlayGame *game, const P2eNetPlayHost *host, uint64_t seed);
/* The server from the settings, or NULL when they cannot be used. Any session
 * is dropped. */
void p2e_netplay_server(P2eNetPlay *play, const P2eUdpEndpoint *server);
/* Once per displayed frame, before the ticks: take what has arrived, send what
 * the handshake owes and decide the state. */
P2eNetPlayState p2e_netplay_frame(P2eNetPlay *play, uint64_t now_ms, const P2eNetPlayFacts *facts);
/* Once per 60 Hz tick: send the held input and run the views. Buttons and axes
 * outside what the protocol carries are cleared. */
void p2e_netplay_tick(P2eNetPlay *play, uint64_t now_ms, const P2eNetInputSample *held);
/* Whether the player can ask to try again in this state. */
int p2e_netplay_retryable(P2eNetPlayState state);
/* Try again: the next frame begins anew. Returns P2E_NETPLAY_READ_CONFIG and
 * P2E_NETPLAY_RESTART_ADDRESS bits. */
unsigned p2e_netplay_retry(P2eNetPlay *play);
const char *p2e_netplay_name(P2eNetPlayState state);
/* What to tell the player: the number of lines written, 0 while playing.
 * `detail` is the settings' problem for BAD_CONFIG, or NULL. */
unsigned p2e_netplay_message(const P2eNetPlay *play, const char *detail,
                             char lines[P2E_NETPLAY_LINES][P2E_NETPLAY_LINE]);

#ifdef __cplusplus
}
#endif
#endif
