/* The 2D party game over Mercury 2.0 messages (contract C24): two players in
 * one top-down world, the role-playing template's. The server alone simulates
 * and runs the rules behaviours. A client sends held input, takes
 * PARTY_SNAPSHOTs, shows exactly what they say and runs only the view
 * behaviours; it predicts nothing. As p2e/netgame.h: no sockets, no clocks,
 * no allocation, and one caller owns each object. Commands, their repeat and
 * neutral rules, the command clock and sessions are those of the two-actor
 * game. */
#ifndef P2E_NETPARTY_H
#define P2E_NETPARTY_H

#include "p2e/netgame.h"
#include "p2e/netplay.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The authored ID of the second player's body in the role-playing template. */
#define P2E_NETPARTY_TEMPLATE_GUEST UINT64_C(0x52b0000000000002)
/* A seat whose client has been silent this long is free again. */
#define P2E_NETPARTY_IDLE_MS 5000u
/* Ticks between two snapshots over which a client moves what moved. */
#define P2E_NETPARTY_SMOOTH_TICKS P2E_NETGAME_SNAPSHOT_TICKS

/* FNV-1a-64 over "MERCURY-PARTY-1" and the PAK's content hash, little-endian. */
uint64_t p2e_netparty_fingerprint(const P2ePak *pak);
/* Whether the PAK fits the protocol: every scene within P2E_NET_PARTY_ENTITIES
 * entities and, where it has a 2D player, a body for the second one. */
P2eResult p2e_netparty_check(const P2ePak *pak, uint64_t guest_id);

/* --- Server ---------------------------------------------------------------- */

typedef struct P2eNetPartyConfig {
    const P2ePak *pak;  /* the whole file; outlives the server */
    void *arena;        /* P2E_ALIGN aligned, for the largest scene */
    size_t arena_size;
    uint64_t guest_id;  /* authored ID of the second player's body */
    const P2eBehaviour *behaviours; /* outlives the server */
    uint32_t behaviour_count;
} P2eNetPartyConfig;

typedef struct P2eNetPartyServer {
    P2eWorld world;
    P2eGame game;
    P2eActorSet actors;
    P2eNetGameSlot slots[P2E_NET_PARTY_PLAYERS];
    const P2ePak *pak;
    void *arena;
    size_t arena_size;
    uint64_t guest_id;
    const P2eBehaviour *behaviours;
    uint32_t behaviour_count;
    uint32_t guest;         /* the second body in this scene, or P2E_NONE */
    uint32_t tick;          /* next tick to simulate; carries over scenes */
    uint32_t scene_changes;
    uint32_t rejoins;       /* times a body was brought back into a scene */
    uint32_t unbound_scripts;
    uint16_t sounds[P2E_NET_PARTY_SOUNDS]; /* newest first */
    uint16_t sound_newest;
    uint8_t sound_count, bound; /* bound: the scene has players and an actor set */
    uint32_t most_moved, omitted_moved; /* over all snapshots */
    P2eResult status;       /* not P2E_OK: stopped for good */
} P2eNetPartyServer;

/* Starts the PAK's startup scene at tick 0, with nobody seated. What
 * p2e_netparty_check or p2e_world_init return otherwise. */
P2eResult p2e_netparty_server_init(P2eNetPartyServer *server, const P2eNetPartyConfig *config);
/* As p2e_netgame_server_slot and _input. */
void p2e_netparty_server_slot(P2eNetPartyServer *server, unsigned slot, uint32_t session);
void p2e_netparty_server_input(P2eNetPartyServer *server, unsigned slot, const P2eNetInput *input);
/* One 1/60 s tick. With nobody seated nothing happens and no tick passes. */
P2eResult p2e_netparty_server_step(P2eNetPartyServer *server);
int p2e_netparty_server_snapshot_due(const P2eNetPartyServer *server);
/* The state now. Returns 0 and leaves *snapshot alone once stopped. */
int p2e_netparty_server_snapshot(P2eNetPartyServer *server, P2eNetParty *snapshot);

/* --- Client ---------------------------------------------------------------- */

typedef struct P2eNetPartyClient {
    /* The command clock and counters of the two-actor client; link.scene_id is
     * the scene the world holds. */
    P2eNetGameClient link;
    P2eGame game;           /* variables, items and quests, as last received */
    P2eNetParty latest;     /* the newest snapshot taken */
    P2ePlayerState body[P2E_NET_PARTY_PLAYERS]; /* clip and facing as shown */
    uint64_t guest_id;
    const P2eBehaviour *behaviours;
    uint32_t behaviour_count;
    uint32_t want_scene;    /* scene entry to load, or P2E_NONE */
    /* Where what moves is drawn, from the last shown place to the newest. */
    float from[P2E_NET_PARTY_PLAYERS + P2E_NET_PARTY_MOVED][2];
    float to[P2E_NET_PARTY_PLAYERS + P2E_NET_PARTY_MOVED][2];
    uint16_t moving[P2E_NET_PARTY_PLAYERS + P2E_NET_PARTY_MOVED]; /* entity */
    uint8_t moving_count, smooth;
    uint16_t sound_heard;
    /* The server's enabled bits as last applied: only a change of one touches
     * its entity, so that what the views show and hide stays as they left it. */
    uint8_t enabled[P2E_NET_PARTY_ENTITIES / 8u];
    uint8_t applied; /* `enabled` is of the scene the world holds */
    uint8_t heard_any, have_latest, slot, loads;
} P2eNetPartyClient;

/* Initialize `world` for the startup scene, with the view behaviours bound.
 * Keep the client where it is: the world points into it. */
P2eResult p2e_netparty_client_init(P2eNetPartyClient *client, P2eWorld *world, const P2ePak *pak,
                                   void *arena, size_t arena_size, uint64_t guest_id,
                                   const P2eBehaviour *behaviours, uint32_t behaviour_count);
/* After the platform has loaded scene world->scene_entry with p2e_world_init,
 * for want_scene: bind the views and show the newest snapshot, if it is for
 * this scene. */
void p2e_netparty_client_entered(P2eNetPartyClient *client, P2eWorld *world);
/* Forget the last session before a new attempt. The world stays. */
void p2e_netparty_client_reset(P2eNetPartyClient *client);
/* The seat WELCOME gave: whose eyes the camera and the views are. */
void p2e_netparty_client_slot(P2eNetPartyClient *client, P2eWorld *world, unsigned slot);
/* Take a delivered PARTY_SNAPSHOT: only one newer than the last that fits this
 * PAK. Returns 1 if taken. The world shows it at once if it is for its scene,
 * and otherwise want_scene names the scene to load. */
int p2e_netparty_client_snapshot(P2eNetPartyClient *client, P2eWorld *world, const P2eNetParty *snapshot,
                                 const P2eNetWindow *ack);
/* Once per 60 Hz tick: send the held input, as p2e_netgame_client_send. */
P2eNetAction p2e_netparty_client_send(P2eNetPartyClient *client, P2eNetClient *session, uint64_t now_ms,
                                      const P2eNetInputSample *held, P2eNetSend send, void *context);
/* Once per 60 Hz tick: move what is moving a step and run the views, once a
 * snapshot for this scene has been taken. Play and clear world->sounds after. */
void p2e_netparty_client_tick(P2eNetPartyClient *client, P2eWorld *world);
/* Show the newest snapshot exactly, without smoothing: for comparing. */
void p2e_netparty_client_authority(P2eNetPartyClient *client, P2eWorld *world);
/* The adapter for p2e_netplay_init (PlayStation 2 and the tests). */
P2eNetPlayGame p2e_netparty_playing(P2eNetPartyClient *client, P2eWorld *world);

/* --- Both ------------------------------------------------------------------ */

/* The state of `world` as a snapshot carries it, except the tick and the
 * sounds. `bodies` are the player states the clips and facing come from;
 * `guest` is the second body or P2E_NONE; `here` has a bit for each seated
 * player. Returns the number of moved entities that did not fit. */
unsigned p2e_netparty_capture(const P2eWorld *world, const P2eGame *game, uint32_t guest,
                              const P2ePlayerState *const bodies[P2E_NET_PARTY_PLAYERS], unsigned here,
                              P2eNetParty *out);

#ifdef __cplusplus
}
#endif
#endif
