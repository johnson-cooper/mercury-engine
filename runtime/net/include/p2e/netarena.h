/* The first-person arena over Mercury 2.0 messages (contract C14). The server
 * alone simulates and runs the rules behaviours; a client sends held input,
 * takes WORLD_SNAPSHOTs and runs only the view behaviours. It predicts its own
 * actor's movement (p2e/predict.h) and draws the rest between snapshots
 * (p2e/interpolate.h). As p2e/netgame.h: no sockets, no clocks, no allocation,
 * and one caller owns each object. Commands, their repeat and neutral rules,
 * the command clock and sessions are those of the two-actor game. */
#ifndef P2E_NETARENA_H
#define P2E_NETARENA_H

#include "p2e/interpolate.h"
#include "p2e/lagcomp.h"
#include "p2e/netgame.h"
#include "p2e/netplay.h"
#include "p2e/predict.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The authored IDs of the second, third and fourth players in the arena
 * template. */
#define P2E_NETARENA_TEMPLATE_GUEST UINT64_C(0xa11e4a0000000002)
#define P2E_NETARENA_TEMPLATE_THIRD UINT64_C(0xa11e4a0000000003)
#define P2E_NETARENA_TEMPLATE_FOURTH UINT64_C(0xa11e4a0000000004)
/* Dense entity indices, as one bit each. */
#define P2E_NETARENA_MASK_BYTES ((P2E_MAX_ENTITIES + 7u) / 8u)

/* FNV-1a-64 over "MERCURY-FPS-1" and the PAK's content hash, little-endian. */
uint64_t p2e_netarena_fingerprint(const P2ePak *pak);

/* --- Server ---------------------------------------------------------------- */

typedef struct P2eNetArenaConfig {
    const P2ePak *pak;  /* the whole file; outlives the server */
    void *arena;        /* P2E_ALIGN aligned, for the largest scene played */
    size_t arena_size;
    uint64_t guest_id;  /* authored ID of the second player's entity */
    const P2eBehaviour *behaviours; /* outlives the server */
    uint32_t behaviour_count;
    /* People in the match: 1 to P2E_ACTOR_SLOTS. With 1 no actor set is bound,
     * so the rules give the second side to the computer. */
    uint32_t players;
    /* The third and fourth players' entities, needed for that many. */
    uint64_t more_ids[P2E_ACTOR_SLOTS - 2u];
} P2eNetArenaConfig;

typedef struct P2eNetArenaServer {
    P2eWorld world;
    P2eGame game;
    P2eActorSet actors;
    P2eNetGameSlot slots[P2E_ACTOR_SLOTS];
    const P2ePak *pak;
    void *arena;
    size_t arena_size;
    uint64_t guest_id, more_ids[P2E_ACTOR_SLOTS - 2u];
    uint32_t guest; /* the second player's entity in the current scene */
    const P2eBehaviour *behaviours;
    uint32_t behaviour_count, players;
    uint32_t tick; /* next tick to simulate; carries over restarts */
    uint32_t scene_changes;
    uint32_t unbound_scripts;
    /* Over all snapshots taken: the most differing entities one had, and how
     * many did not fit (the lowest indices are sent). */
    uint32_t most_entities, omitted_entities;
    /* Per actor, for the snapshot: changes when it is put somewhere else. */
    uint32_t warps[P2E_ACTOR_SLOTS];
    uint8_t serial[P2E_ACTOR_SLOTS];
    uint8_t replicated[P2E_NETARENA_MASK_BYTES]; /* 3D entities that are not actors */
    P2eLagComp lag;   /* judges people's shots; see p2e/lagcomp.h */
    P2eResult status; /* not P2E_OK: stopped for good */
} P2eNetArenaServer;

/* Starts the PAK's startup scene at tick 0. P2E_ERR_FORMAT without a
 * first-person player or a usable entity for each other one, P2E_ERR_LIMIT for
 * a player count outside 1 to P2E_ACTOR_SLOTS, and what p2e_world_init returns
 * otherwise. */
P2eResult p2e_netarena_server_init(P2eNetArenaServer *server, const P2eNetArenaConfig *config);
/* As p2e_netgame_server_slot and _input. `ack` is what the datagram
 * acknowledged (P2eNetSlot.input_ack): without it, or without
 * p2e_netarena_server_sent, its shots are judged at the present. */
void p2e_netarena_server_slot(P2eNetArenaServer *server, unsigned slot, uint32_t session);
void p2e_netarena_server_input(P2eNetArenaServer *server, unsigned slot, const P2eNetInput *input,
                               const P2eNetWindow *ack);
/* The snapshot of `next_tick` went to `slot` as datagram `sequence`
 * (P2eNetSlot.next_sequence before an accepted send). */
void p2e_netarena_server_sent(P2eNetArenaServer *server, unsigned slot, uint32_t sequence, uint32_t next_tick);
/* One 1/60 s tick; a restart or scene change is entered in the same call. */
P2eResult p2e_netarena_server_step(P2eNetArenaServer *server);
int p2e_netarena_server_snapshot_due(const P2eNetArenaServer *server);
/* The state now. Returns 0 and leaves *snapshot alone once stopped. */
int p2e_netarena_server_snapshot(P2eNetArenaServer *server, P2eNetWorldSnapshot *snapshot);

/* --- Client ---------------------------------------------------------------- */

typedef struct P2eNetArenaClient {
    /* The command clock and counters of the two-actor client. Send with
     * p2e_netgame_client_send(&link, ...), and read link.status, have_snapshot,
     * next_tick, accepted, stale, mismatched and rtt_ticks. Its positions are
     * unused. */
    P2eNetGameClient link;
    P2eGame game;          /* the variables, as last received */
    P2eActorSet actors;
    uint8_t replicated[P2E_NETARENA_MASK_BYTES];
    P2ePredict predict;        /* one's own actor */
    P2eInterpolate interpolate; /* the others; holds the snapshots */
    uint8_t slot;              /* from p2e_netarena_client_slot */
} P2eNetArenaClient;

/* Initialize a world for the startup scene with the views of `behaviours`
 * bound and the second player in place. Use an aligned arena, the whole PAK
 * loaded, and keep the client where it is: the world points into it. */
P2eResult p2e_netarena_client_init(P2eNetArenaClient *client, P2eWorld *world, const P2ePak *pak,
                                   void *arena, size_t arena_size, uint64_t guest_id,
                                   const P2eBehaviour *behaviours, uint32_t behaviour_count);
/* Bind one more player after init, as p2e_actors_add: the third, then the
 * fourth. A snapshot with more actors than are bound is refused. */
P2eResult p2e_netarena_client_add(P2eNetArenaClient *client, P2eWorld *world, uint64_t id);
/* Forget the last session before a new attempt: the command clock, the
 * snapshot history and a scene change. The world stays as last received. */
void p2e_netarena_client_reset(P2eNetArenaClient *client);
/* The slot WELCOME gave: whose eyes the views draw for, and who is predicted. */
void p2e_netarena_client_slot(P2eNetArenaClient *client, P2eWorld *world, unsigned slot);
/* Take a delivered WORLD_SNAPSHOT: the variables at once, the actors and every
 * other 3D entity (as authored unless listed) as the render clock reaches it,
 * and one's own actor predicted from it. Only one newer than the last that names this scene and only replicated entities.
 * Returns 1 if taken. `ack` is the session's snapshot_ack, or NULL. */
int p2e_netarena_client_snapshot(P2eNetArenaClient *client, P2eWorld *world,
                                 const P2eNetWorldSnapshot *snapshot, const P2eNetWindow *ack);
/* Once per 60 Hz tick: build and send the INPUT of the held state, as
 * p2e_netgame_client_send, and predict what it does. */
P2eNetAction p2e_netarena_client_send(P2eNetArenaClient *client, P2eWorld *world, P2eNetClient *session,
                                      uint64_t now_ms, const P2eNetInputSample *held, P2eNetSend send,
                                      void *context);
/* Once per 60 Hz tick: show the predicted actor, draw the rest at the render
 * clock and run the views, if a snapshot has been taken. Play and clear world->sounds afterwards. */
void p2e_netarena_client_tick(P2eNetArenaClient *client, P2eWorld *world);
/* Write the newest snapshot into the world exactly as the server sent it, with
 * no prediction or interpolation: for comparing with the server. The next tick or snapshot
 * shows the client's own picture again. */
void p2e_netarena_client_authority(P2eNetArenaClient *client, P2eWorld *world);

/* The adapter for p2e_netplay_init (PlayStation 2 and the tests). */
P2eNetPlayGame p2e_netarena_playing(P2eNetArenaClient *client, P2eWorld *world);

/* --- Wire units ------------------------------------------------------------ */

/* Rounded to nearest and held inside the field. */
int32_t p2e_netarena_fine(float position);  /* 1/256 unit, actors */
int16_t p2e_netarena_coarse(float position); /* 1/64 unit, entities */
int16_t p2e_netarena_unit(float component); /* 1/32767, rotations */
int16_t p2e_netarena_angle(float radians);  /* wrapped, 32767 is pi */

#ifdef __cplusplus
}
#endif
#endif
