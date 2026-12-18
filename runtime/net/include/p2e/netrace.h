/* The networked race over Mercury 2.0 messages (contract C25, proposed): the
 * racing template's cars on a dedicated server. The server alone drives the
 * world: the vehicle step, the checkpoints, the laps, the order, the finish
 * and the results. A client sends held controls (cross, square, circle and the
 * left stick or D-pad: throttle, brake, handbrake and steering) through INPUT,
 * takes RACE_SNAPSHOTs, predicts its own car with the same 1/60 s step
 * (p2e_vehicle_advance) and draws the others between snapshots a short delay
 * behind. As p2e/netarena.h: no sockets, no clocks, no allocation, and one
 * caller owns each object. Commands, their repeat and neutral rules, the
 * command clock and sessions are those of the other games (p2e/netgame.h). */
#ifndef P2E_NETRACE_H
#define P2E_NETRACE_H

#include "p2e/game.h"
#include "p2e/netgame.h"
#include "p2e/netmatch.h"
#include "p2e/netplay.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_NETRACE_CARS P2E_NET_RACE_CARS
/* The car entities carry these tags ("car0" to "car3"); car n belongs to seat
 * n, the computer's cars follow the seats. */
#define P2E_NETRACE_FINISH_GRACE_TICKS (20u * 60u) /* what the rest have after the first finish */
/* Commands kept for prediction, by tick; a power of two. */
#define P2E_NETRACE_HISTORY 64u
/* At most this many commands are run again after a snapshot (0.4 s). With more
 * unanswered, which is a round trip over about 350 ms, the car is drawn from
 * the snapshot as the others are and answers the pad late. */
#define P2E_NETRACE_REPLAY_MAX 24u
/* A correction up to this many metres is blended away, a larger one taken. */
#define P2E_NETRACE_SNAP_METRES 2.0f
#define P2E_NETRACE_SNAP_RADIANS 0.6f
/* What is left of a correction after each tick: about 90% is gone in 0.25 s. */
#define P2E_NETRACE_BLEND 0.85f
/* Ticks behind the newest snapshot that the other cars are drawn (133 ms): two
 * snapshot intervals, so that one lost snapshot does not stop them. */
#define P2E_NETRACE_DELAY 8u
#define P2E_NETRACE_SNAPSHOTS 8u
/* Something this far apart (a car put back on the track) is not drawn on the way. */
#define P2E_NETRACE_JUMP_METRES 6.0f
#define P2E_NETRACE_RESYNC 16
#define P2E_NETRACE_PARTS 16u
/* The pilot drives at this share of the car's own computer speed: a car that a person steers has less
 * steering than the template's rivals and cannot take a corner at their speed. */
#define P2E_NETRACE_PILOT_SKILL 0.8f

/* What the clients' views read, as variables of the client's game. */
#define P2E_NETRACE_VAR_STATE 48u   /* P2eNetMatchState */
#define P2E_NETRACE_VAR_SECONDS 49u /* left in the countdown, results and a limited race */
#define P2E_NETRACE_VAR_SLOT 50u    /* this client's seat */
#define P2E_NETRACE_VAR_CARS 51u    /* in the race */
#define P2E_NETRACE_VAR_SEATED 52u  /* a bit a seat */
#define P2E_NETRACE_VAR_READY 53u
#define P2E_NETRACE_VAR_FINISHED 54u /* a bit a car: finished */
#define P2E_NETRACE_VAR_SEATS 55u    /* seats for people: the cars after them are the computer's */

/* FNV-1a-64 over "MERCURY-RACE-1" and the PAK's content hash, little-endian. */
uint64_t p2e_netrace_fingerprint(const P2ePak *pak);
/* The PAK entry of the nth networked race scene (1 based, in PAK order): one
 * with a track and vehicles that all are script-driven. P2E_NONE past the last. */
uint32_t p2e_netrace_scene(const P2ePak *pak, uint32_t number);

/* The controls a held input means; the server and the client's prediction use
 * this one function. Cross is throttle, square brake, circle handbrake; the
 * D-pad or left stick steers (left_x 1 is right). */
typedef struct P2eNetRaceControls {
    float throttle, brake, steer;
    uint8_t handbrake;
} P2eNetRaceControls;
void p2e_netrace_controls(const P2eInput *input, P2eNetRaceControls *controls);

/* --- Server ---------------------------------------------------------------- */

typedef struct P2eNetRaceConfig {
    const P2ePak *pak;  /* the whole file; outlives the server */
    void *arena;        /* P2E_ALIGN aligned, for the largest scene played */
    size_t arena_size;
    uint32_t players;   /* seats for people, 1 to 4 */
    uint32_t ai;        /* computer drivers, 0 to 3, with players + ai at most 4 */
    /* The lifecycle (p2e/netmatch.h): `seats` equals `players`, `rotation`
     * holds `match->maps` entries of race scenes of the PAK. */
    const P2eNetMatchConfig *match;
    const uint32_t *rotation;
    uint32_t grace_ticks; /* after the first finish, 1 to an hour; 0 for the default */
} P2eNetRaceConfig;

typedef struct P2eNetRaceResultCar {
    uint8_t place;        /* 1 leads */
    uint8_t finished;     /* crossed the line on the last lap */
    uint8_t computer;     /* the computer's car */
    uint8_t out;          /* its player left, or never came: not racing at the end */
    uint8_t laps;         /* completed */
    uint32_t finish_steps;
} P2eNetRaceResultCar;

/* How the last race ended, for the log and the tests. */
typedef struct P2eNetRaceResult {
    uint32_t number, map, scene_entry, ticks; /* ticks of play */
    uint8_t cars, timed_out, seated;
    P2eNetRaceResultCar car[P2E_NETRACE_CARS];
} P2eNetRaceResult;

typedef struct P2eNetRaceServer {
    P2eWorld world;
    P2eGame game;
    P2eNetGameSlot slots[P2E_NETRACE_CARS];
    const P2ePak *pak;
    void *arena;
    size_t arena_size;
    uint32_t players, ai, cars, grace_ticks;
    uint32_t entity[P2E_NETRACE_CARS]; /* of the current scene */
    float last[P2E_NETRACE_CARS][3];   /* where each car was: a jump is a put back */
    uint8_t serial[P2E_NETRACE_CARS];
    uint8_t out[P2E_NETRACE_CARS];     /* no longer racing: its player left or never came */
    uint8_t racing[P2E_NETRACE_CARS];  /* has had a player since the start */
    uint32_t done[P2E_NETRACE_CARS];   /* tick after the one it finished in, or 0 */
    uint32_t tick;                     /* next tick to simulate; carries over maps */
    uint32_t began_tick, first_finish;  /* first_finish: tick of the first finisher, or 0 */
    uint32_t unbound_scripts;
    P2eNetMatch match;
    uint32_t rotation[P2E_NETMATCH_MAPS];
    P2eNetRaceResult result; /* the last, valid once `results` is above 0 */
    uint32_t results, loads; /* races finished; maps entered for a race */
    uint32_t put_backs;      /* cars put back on the track by the rules */
    P2eResult status;        /* not P2E_OK: stopped for good */
} P2eNetRaceServer;

/* Starts the first scene of the rotation. P2E_ERR_FORMAT for a scene that is
 * not a race scene or has fewer cars than seats, P2E_ERR_LIMIT for counts
 * outside the bounds above, and what p2e_world_init returns otherwise. */
P2eResult p2e_netrace_server_init(P2eNetRaceServer *server, const P2eNetRaceConfig *config);
/* As p2e_netgame_server_slot and _input. */
void p2e_netrace_server_slot(P2eNetRaceServer *server, unsigned slot, uint32_t session);
void p2e_netrace_server_input(P2eNetRaceServer *server, unsigned slot, const P2eNetInput *input);
/* One 1/60 s tick. The lifecycle counts in every state and the world is stepped only while
 * playing; Start or Cross held by a seat during the ready check is its ready. */
P2eResult p2e_netrace_server_step(P2eNetRaceServer *server);
int p2e_netrace_server_snapshot_due(const P2eNetRaceServer *server);
/* The state now. Returns 0 and leaves *race alone once stopped. */
int p2e_netrace_server_snapshot(const P2eNetRaceServer *server, P2eNetRace *race);

/* --- Client ---------------------------------------------------------------- */

typedef struct P2eNetRaceCommand {
    uint32_t tick;
    P2eNetRaceControls controls;
    uint8_t held; /* whether there is one */
} P2eNetRaceCommand;

typedef struct P2eNetRaceStats {
    uint32_t commands;   /* predicted as they were sent */
    uint32_t replayed;   /* commands run again after snapshots */
    uint32_t reconciled; /* snapshots compared with a prediction */
    uint32_t corrected;  /* of those, ones that moved the car by 1 cm or more */
    uint32_t blended, snapped, skipped; /* how corrections were applied; skipped: too many unanswered */
    uint32_t most_replayed;             /* commands, in one call */
    float error_sum, error_max;         /* of the corrections, metres */
} P2eNetRaceStats;

typedef struct P2eNetRaceClient {
    /* The command clock and counters of the two-actor client. Send with
     * p2e_netrace_client_send, and read link.status, have_snapshot, next_tick,
     * accepted, stale, mismatched and rtt_ticks. */
    P2eNetGameClient link;
    P2eGame game; /* the variables the views read, from the newest snapshot */
    P2eNetMatchView match;
    uint8_t slot, cars, laps;
    uint32_t entity[P2E_NETRACE_CARS];
    /* The snapshots, for drawing the other cars behind the newest. */
    P2eNetRace ring[P2E_NETRACE_SNAPSHOTS];
    uint8_t count, newest, part;
    uint32_t render, since, held, resyncs;
    /* Prediction of one's own car. */
    P2eNetRaceCommand history[P2E_NETRACE_HISTORY];
    P2eVehicleState state; /* after the command of tick `end` - 1 */
    float offset[3], yaw_offset; /* what is left of a correction to blend away */
    uint32_t end;
    uint8_t known, serial; /* reconciled once; the car's serial it was then */
    P2eNetRaceStats stats;
    /* A snapshot of another race scene is kept until the caller has loaded that
     * scene and called p2e_netrace_client_entered. */
    uint32_t want_scene; /* PAK entry, or P2E_NONE */
    uint32_t scene_loads;
    P2eNetRace waiting;
    uint8_t have_waiting;
    const P2eBehaviour *behaviours;
    uint32_t behaviour_count;
    /* The pilot's own state of the car: the prediction, with the gates and laps it has passed itself (the
     * snapshots that confirm them come a round trip later) and the counters the computer driver keeps. */
    P2eVehicleState pilot;
    float pilot_was[3];
    uint8_t pilot_live, pilot_serial;
} P2eNetRaceClient;

/* Initialize a world for the first race scene with the views of `behaviours`
 * bound. Use an aligned arena, the whole PAK loaded, and keep the client where
 * it is: the world points into it. */
P2eResult p2e_netrace_client_init(P2eNetRaceClient *client, P2eWorld *world, const P2ePak *pak, void *arena,
                                  size_t arena_size, const P2eBehaviour *behaviours, uint32_t behaviour_count);
/* After the caller initialized `world` for client->want_scene (p2e_world_init
 * on the same arena, with the PAK's group loaded where there is one): bind the
 * views and take the snapshot that named the scene. */
P2eResult p2e_netrace_client_entered(P2eNetRaceClient *client, P2eWorld *world);
/* Forget the last session before a new attempt. The world stays as last received. */
void p2e_netrace_client_reset(P2eNetRaceClient *client);
/* The slot WELCOME gave: the car that is one's own and predicted. */
void p2e_netrace_client_slot(P2eNetRaceClient *client, P2eWorld *world, unsigned slot);
/* Take a delivered RACE_SNAPSHOT: only one newer than the last. Returns 1 if taken. */
int p2e_netrace_client_snapshot(P2eNetRaceClient *client, P2eWorld *world, const P2eNetRace *race,
                                const P2eNetWindow *ack);
/* Once per 60 Hz tick: build and send the INPUT of the held state, as
 * p2e_netgame_client_send, and predict what it does. */
P2eNetAction p2e_netrace_client_send(P2eNetRaceClient *client, P2eWorld *world, P2eNetClient *session,
                                     uint64_t now_ms, const P2eNetInputSample *held, P2eNetSend send, void *context);
/* Once per 60 Hz tick: show the predicted car and the others at the render
 * clock, then run the views, if a snapshot has been taken. */
void p2e_netrace_client_tick(P2eNetRaceClient *client, P2eWorld *world);
/* Show the newest snapshot exactly as the server sent it, with no prediction or
 * interpolation, for comparing with the server. */
void p2e_netrace_client_authority(P2eNetRaceClient *client, P2eWorld *world);
/* A held input that drives the own car round the track with the engine's
 * computer driver, from the predicted state: for scripted clients and tests.
 * The speed share is P2E_NETRACE_PILOT_SKILL. Neutral until the car is known and has control. */
void p2e_netrace_client_pilot(P2eNetRaceClient *client, P2eWorld *world, P2eNetInputSample *held);

/* The adapter for p2e_netplay_init (PlayStation 2 and the tests). */
P2eNetPlayGame p2e_netrace_playing(P2eNetRaceClient *client, P2eWorld *world);

/* The name of a seat's car for a screen: "YOU" is the caller's choice; this is
 * "P1" to "P4" for people and the template's names for the computer's. */
const char *p2e_netrace_car_name(unsigned car, int computer);

#ifdef __cplusplus
}
#endif
#endif
