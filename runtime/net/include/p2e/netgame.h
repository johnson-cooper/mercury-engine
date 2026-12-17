/* The authoritative two-actor 2D game over Mercury 1.0 messages. The server
 * alone simulates; a client sends held input and applies snapshots. No
 * sockets, no clocks and no allocation: the caller owns all storage, moves the
 * datagrams (see p2e/session.h) and paces both sides at 60 Hz. One caller owns
 * each object. */
#ifndef P2E_NETGAME_H
#define P2E_NETGAME_H

#include "p2e/actors.h"
#include "p2e/game.h"
#include "p2e/net.h"
#include "p2e/session.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_NETGAME_PLAYERS 2u /* the 2D game's */
#define P2E_NETGAME_SIMULATION_HZ 60u
#define P2E_NETGAME_SNAPSHOT_HZ 15u
#define P2E_NETGAME_SNAPSHOT_TICKS (P2E_NETGAME_SIMULATION_HZ / P2E_NETGAME_SNAPSHOT_HZ)
/* A command is taken for ticks next .. next + WINDOW - 1. A power of two: a
 * tick's place in the queue survives the wrap of the tick counter. */
#define P2E_NETGAME_WINDOW 32u
#define P2E_NETGAME_REPEAT_TICKS 15u /* D-019 */
/* Target ahead of a fresh snapshot: six ticks on the low-delay path, or the
 * measured RTT plus two scheduling ticks. Supports steady RTT through 48 ticks (800 ms)
 * at 60 Hz. Above that the server may count commands as old. */
#define P2E_NETGAME_LEAD_MIN 6u
#define P2E_NETGAME_RTT_MAX 48u
#define P2E_NETGAME_LEAD_MAX (P2E_NETGAME_RTT_MAX + 2u)
#define P2E_NETGAME_SEND_HISTORY 64u /* power of two, indexed by sequence */
#define P2E_NETGAME_RTT_SAMPLES 8u
/* Authored IDs a session may name for the second actor, one per scene. */
#define P2E_NETGAME_ACTOR_IDS 8u

/* FNV-1a-64 over "MERCURY-2D-1" and the PAK's content hash, little-endian. */
uint64_t p2e_netgame_fingerprint(const P2ePak *pak);

/* --- Server ---------------------------------------------------------------- */

/* All counts wrap modulo 2^32 and stay with the slot when its player changes. */
typedef struct P2eNetGameSlotCounters {
    /* Samples offered. INPUT repeats up to three earlier samples, so
     * duplicates and old ones are normal traffic, not loss. */
    uint32_t accepted, duplicate, old, early;
    /* Ticks simulated for this slot after its first command: with a command
     * of its own, repeating the last one, or neutral after the repeat limit. */
    uint32_t applied, repeated, neutral;
} P2eNetGameSlotCounters;

typedef struct P2eNetGameSlot {
    P2eNetInputSample queue[P2E_NETGAME_WINDOW]; /* by tick modulo WINDOW */
    P2eNetInputSample last;                      /* applied state */
    uint32_t queued;                             /* bit per queue entry */
    /* INPUT's view_lag, per queue entry and of the command last applied. */
    uint8_t lags[P2E_NETGAME_WINDOW], lag;
    uint32_t session;                            /* 0: nobody */
    uint8_t missing, started;
    P2eNetGameSlotCounters count;
} P2eNetGameSlot;

typedef struct P2eNetGameConfig {
    const P2ePak *pak;  /* the whole file; outlives the server */
    void *arena;        /* P2E_ALIGN aligned, for the largest scene played */
    size_t arena_size;
    /* The second actor: in each scene, the first of these that
     * p2e_actors_bind accepts. 1 to P2E_NETGAME_ACTOR_IDS, copied. */
    const uint64_t *actor_ids;
    uint32_t actor_id_count;
    const P2eBehaviour *behaviours; /* may be NULL; outlives the server */
    uint32_t behaviour_count;
} P2eNetGameConfig;

typedef struct P2eNetGameServer {
    P2eWorld world;
    P2eGame game;
    P2eActorSet actors;
    P2eNetGameSlot slots[P2E_NETGAME_PLAYERS];
    const P2ePak *pak;
    void *arena;
    size_t arena_size;
    uint64_t actor_ids[P2E_NETGAME_ACTOR_IDS];
    uint32_t actor_id_count;
    const P2eBehaviour *behaviours;
    uint32_t behaviour_count;
    uint32_t tick;            /* next tick to simulate; carries over scene changes */
    uint32_t scene_changes;
    uint32_t unbound_scripts; /* scripts of the current scene with no behaviour */
    P2eResult status;         /* not P2E_OK: stopped for good */
} P2eNetGameServer;

/* Starts the PAK's startup scene at tick 0. P2E_ERR_LIMIT for too many IDs,
 * P2E_ERR_FORMAT for none, or when the scene has no second actor, and what
 * p2e_world_init returns otherwise. */
P2eResult p2e_netgame_server_init(P2eNetGameServer *server, const P2eNetGameConfig *config);
/* Tell the server who holds a slot before each step: the established session
 * ID, or 0. A different value empties the queue and makes the slot neutral.
 * A slot out of range is ignored. */
void p2e_netgame_server_slot(P2eNetGameServer *server, unsigned slot, uint32_t session);
/* Queue the samples of a delivered INPUT. The first command for a tick wins.
 * Ignored for an empty slot, one out of range or a bad sample count. */
void p2e_netgame_server_input(P2eNetGameServer *server, unsigned slot, const P2eNetInput *input);
/* One 1/60 s tick. A scene change rebinds the actors in the same call. A
 * failure (no second actor or no room in the new scene) is returned from then
 * on and stops the simulation; the last good tick stays counted. */
P2eResult p2e_netgame_server_step(P2eNetGameServer *server);
/* Whether the tick just stepped is one to publish. */
int p2e_netgame_server_snapshot_due(const P2eNetGameServer *server);
/* The state now. Returns 0 and leaves *snapshot alone once stopped. */
int p2e_netgame_server_snapshot(const P2eNetGameServer *server, P2eNetSnapshot *snapshot);

/* --- Client ---------------------------------------------------------------- */

typedef enum P2eNetGameClientStatus {
    P2E_NETGAME_RUNNING,
    /* The server moved to another scene of this PAK. Following it is not part
     * of this slice: the client stops applying and sending. */
    P2E_NETGAME_SCENE_CHANGED
} P2eNetGameClientStatus;

typedef struct P2eNetGameClient {
    const P2ePak *pak;
    uint64_t scene_id, actor_ids[P2E_NETGAME_PLAYERS];
    uint32_t entities[P2E_NETGAME_PLAYERS];
    /* Dense indices plus one, using zero for scenes without a bound pair. */
    uint16_t scene_actors[P2E_MAX_ASSETS][P2E_NETGAME_PLAYERS];
    int32_t position[P2E_NETGAME_PLAYERS][2]; /* 1/256 world unit */
    uint32_t next_tick;                   /* of the newest accepted snapshot */
    uint32_t input_tick;                  /* of the next command */
    uint8_t view_lag;                     /* to send with it; see P2eNetInput */
    P2eNetInputSample history[P2E_NET_INPUT_HISTORY]; /* newest first */
    uint8_t history_count, have_snapshot, status;
    uint32_t accepted, stale, mismatched, resyncs;
    uint32_t local_tick;                   /* next 60 Hz input call */
    uint32_t sent_at[P2E_NETGAME_SEND_HISTORY];
    uint32_t sent_next;                    /* one past the newest recorded sequence */
    uint32_t rtt_limited;                  /* samples above P2E_NETGAME_RTT_MAX */
    uint8_t sent_count;
    uint8_t rtt_samples[P2E_NETGAME_RTT_SAMPLES], rtt_count, rtt_cursor;
    uint8_t rtt_ticks;                     /* minimum of the recent samples, capped */
} P2eNetGameClient;

/* Use an aligned arena sized for the largest scene, with the whole PAK loaded.
 * Check candidate scene rosters, then initialize world for the startup scene
 * in the same arena. Only scenes with a bound pair can be accepted as
 * transitions. No scripts are bound. */
P2eResult p2e_netgame_client_init(P2eNetGameClient *client, P2eWorld *world, const P2ePak *pak,
                                  void *arena, size_t arena_size,
                                  const uint64_t *actor_ids, uint32_t actor_id_count);
/* Take a delivered SNAPSHOT: only one newer than the last (serial comparison
 * modulo 2^32) that names this scene and these actors. Returns 1 if taken. */
int p2e_netgame_client_snapshot(P2eNetGameClient *client, const P2eNetSnapshot *snapshot);
/* As above, with the validated snapshot_ack from p2e_net_client_receive_snapshot.
 * Reuses each ACK head at most once and only if it matches a recorded send. */
int p2e_netgame_client_snapshot_acked(P2eNetGameClient *client, const P2eNetSnapshot *snapshot,
                                     const P2eNetWindow *ack);
/* Once per 60 Hz tick: record the held state and fill the INPUT to send, with
 * up to three earlier samples. Returns 0, leaving *input alone, before the
 * first snapshot and after a scene change. */
int p2e_netgame_client_input(P2eNetGameClient *client, const P2eNetInputSample *held, P2eNetInput *input);
/* Once per 60 Hz tick, builds and sends INPUT and records successful sends
 * for RTT measurement. Initialize both client objects for each attempt. Use
 * this in place of calling p2e_netgame_client_input and p2e_net_client_send. */
P2eNetAction p2e_netgame_client_send(P2eNetGameClient *client, P2eNetClient *session, uint64_t now_ms,
                                    const P2eNetInputSample *held, P2eNetSend send, void *context);
/* Write the newest positions into a world holding the client's scene: each
 * actor's position and its own matrix translation, nothing derived from them.
 * Returns 0 and writes nothing without a snapshot or for another scene. */
int p2e_netgame_client_apply(const P2eNetGameClient *client, P2eWorld *world);

#ifdef __cplusplus
}
#endif
#endif
