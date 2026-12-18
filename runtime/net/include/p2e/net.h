/* Mercury 2.0 datagrams. See docs/NETWORK_PROTOCOL.md for the wire format. */
#ifndef P2E_NET_H
#define P2E_NET_H

#include <stddef.h>
#include <stdint.h>

#include "p2e/netmatch.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_NET_HEADER_BYTES 28u
#define P2E_NET_MAX_BYTES 1200u
#define P2E_NET_VERSION 2u
#define P2E_NET_INPUT_HISTORY 4u
#define P2E_NET_SNAPSHOT_ACTORS 2u /* the 2D game's SNAPSHOT */
#define P2E_NET_WORLD_ACTORS 4u    /* WORLD_SNAPSHOT carries 1 to this many */
#define P2E_NET_WORLD_VARS 48u
#define P2E_NET_WORLD_ENTITIES 48u

enum {
    P2E_NET_HELLO = 1,
    P2E_NET_WELCOME = 2,
    P2E_NET_REJECT = 3,
    P2E_NET_ACK_ONLY = 4,
    P2E_NET_READY = 5,
    P2E_NET_INPUT = 6,
    P2E_NET_SNAPSHOT = 7,
    P2E_NET_WORLD_SNAPSHOT = 8,
    P2E_NET_PARTY_SNAPSHOT = 9,
    P2E_NET_RACE_SNAPSHOT = 10
};

enum { P2E_NET_CONTENT_MISMATCH = 1, P2E_NET_CAPACITY_UNAVAILABLE = 2 };

/* Zero-initialize one window per direction per session. Copy the receive
 * window into an outgoing packet's ack to report receipt. */
typedef struct P2eNetWindow {
    uint32_t newest, history;
    uint8_t valid; /* 0 or 1, independent of whether newest is zero */
} P2eNetWindow;

typedef enum P2eNetReceipt {
    P2E_NET_ACCEPTED,
    P2E_NET_DUPLICATE,
    P2E_NET_STALE,
    P2E_NET_AMBIGUOUS
} P2eNetReceipt;

/* Call only after session and endpoint checks. Only ACCEPTED changes the window. */
P2eNetReceipt p2e_net_record(P2eNetWindow *window, uint32_t sequence);
int p2e_net_acked(const P2eNetWindow *ack, uint32_t sequence);

typedef struct P2eNetInputSample {
    uint16_t buttons;
    int16_t left_x, left_y, right_x, right_y;
} P2eNetInputSample;

typedef struct P2eNetInput {
    uint32_t newest_tick;
    uint8_t count;
    /* How many ticks before newest_tick lay the state the sender was looking
     * at; 0 for no claim. The arena server bounds it (p2e/lagcomp.h). */
    uint8_t view_lag;
    P2eNetInputSample samples[P2E_NET_INPUT_HISTORY]; /* newest first */
} P2eNetInput;

typedef struct P2eNetActorPosition {
    uint64_t entity_id;
    int32_t x, y; /* 1/256 world unit */
} P2eNetActorPosition;

typedef struct P2eNetSnapshot {
    uint64_t scene_id;
    uint32_t next_tick;
    P2eNetActorPosition actors[P2E_NET_SNAPSHOT_ACTORS]; /* slot order */
} P2eNetSnapshot;

/* Flags of a world actor. */
#define P2E_NET_ACTOR_GROUNDED 1u
#define P2E_NET_ACTOR_ACTIVE 2u /* in the level and moving */
/* A position or speed in a WORLD_SNAPSHOT is finite and within +- this. */
#define P2E_NET_COORDINATE_MAX 131072.0f

/* What a client needs to carry an actor's movement on from this state. */
typedef struct P2eNetWorldActor {
    float position[3];    /* world units, the eye; sent as IEEE 754 bits */
    float rise;           /* vertical speed, +up */
    int16_t yaw, pitch;   /* fraction of pi: 32767 is pi */
    uint16_t buttons;     /* held on the last simulated tick */
    uint8_t flags;        /* P2E_NET_ACTOR_* */
    uint8_t serial;       /* changes when the actor is put somewhere else */
} P2eNetWorldActor;

typedef struct P2eNetWorldEntity {
    uint16_t index;       /* dense index in the scene */
    uint8_t flags;        /* bit 0: enabled */
    int16_t position[3];  /* 1/64 world unit */
    int16_t rotation[4];  /* unit quaternion x,y,z,w in 1/32767 */
} P2eNetWorldEntity;

typedef struct P2eNetWorldSnapshot {
    uint64_t scene_id;
    uint32_t next_tick;
    P2eNetMatchInfo match; /* the lifecycle: state, who is seated and ready, seconds left */
    uint8_t actor_count;  /* 1..P2E_NET_WORLD_ACTORS entries of `actors` */
    P2eNetWorldActor actors[P2E_NET_WORLD_ACTORS]; /* slot order */
    int32_t var[P2E_NET_WORLD_VARS];
    uint8_t count;        /* entries of `entities`, by rising index */
    P2eNetWorldEntity entities[P2E_NET_WORLD_ENTITIES];
} P2eNetWorldSnapshot;

/* PARTY_SNAPSHOT: everything a client of the 2D party game shows (contract
 * C24). Each one is complete, so a lost one costs nothing. */
#define P2E_NET_PARTY_PLAYERS 2u
#define P2E_NET_PARTY_VARS 32u     /* game variables 0 to 31 */
#define P2E_NET_PARTY_ITEMS 128u   /* P2E_DATA_ITEMS */
#define P2E_NET_PARTY_QUESTS 32u   /* P2E_DATA_QUESTS */
#define P2E_NET_PARTY_ENTITIES 512u /* a scene of a party game has at most this many */
#define P2E_NET_PARTY_MOVED 48u    /* entities away from where they were authored */
#define P2E_NET_PARTY_SOUNDS 4u    /* the newest sounds, so that a loss does not drop one */
#define P2E_NET_PARTY_NO_FOCUS 0xFFFFu
/* Flags of a party player. */
#define P2E_NET_PARTY_HERE 1u      /* seated and in the level */
#define P2E_NET_PARTY_FACE_LEFT 2u

typedef struct P2eNetPartyPlayer {
    int32_t x, y;  /* 1/256 world unit */
    uint8_t clip;  /* the sprite clip it shows */
    uint8_t flags; /* P2E_NET_PARTY_* */
} P2eNetPartyPlayer;

typedef struct P2eNetPartyMoved {
    uint16_t entity; /* dense index in the scene */
    int16_t x, y;    /* 1/4 world unit */
    uint8_t clip;    /* 0: the sprite's own; else the forced clip plus one */
} P2eNetPartyMoved;

typedef struct P2eNetParty {
    uint64_t scene_id;
    uint32_t next_tick;
    uint16_t entity_count; /* of the scene, 1 to P2E_NET_PARTY_ENTITIES */
    uint8_t moved_count, item_count, quest_count;
    uint8_t fade;          /* 0 clear, 255 black */
    uint16_t dialogue;     /* the open conversation's index plus one, or 0 */
    uint16_t node;         /* its node; 0 when none is open */
    uint16_t focus;        /* the menu's entity, or P2E_NET_PARTY_NO_FOCUS */
    uint8_t highlight[4];
    uint16_t sound_newest; /* the number of sounds[0]; sounds[i] is number sound_newest - i */
    uint8_t sound_count;
    uint16_t sounds[P2E_NET_PARTY_SOUNDS]; /* PAK entries, newest first */
    P2eNetPartyPlayer players[P2E_NET_PARTY_PLAYERS];
    int32_t var[P2E_NET_PARTY_VARS];
    uint8_t items[P2E_NET_PARTY_ITEMS];   /* counts, `item_count` of them */
    uint8_t stages[P2E_NET_PARTY_QUESTS]; /* `quest_count` of them */
    uint8_t equipped[3];
    uint8_t enabled[P2E_NET_PARTY_ENTITIES / 8u]; /* a bit for each entity */
    P2eNetPartyMoved moved[P2E_NET_PARTY_MOVED];  /* by rising entity */
} P2eNetParty;

/* RACE_SNAPSHOT: the cars of a networked race and how the lifecycle stands (contract C25).
 * Each one is complete, so a lost one costs nothing. A car is the state that a vehicle
 * step needs to go on from (p2e/game.h, P2eVehicleState) and the race's own: where it is
 * in the order and what time it finished with. */
#define P2E_NET_RACE_CARS 4u
/* Flags of a car. */
#define P2E_NET_CAR_GROUNDED 1u
#define P2E_NET_CAR_CONTROL 2u   /* its driver is heard (not held, not finished) */
#define P2E_NET_CAR_ACTIVE 4u    /* in the race; a seat nobody takes has no car */
#define P2E_NET_CAR_WRONG_WAY 8u
#define P2E_NET_CAR_COMPUTER 16u /* the server's computer driver has it */
#define P2E_NET_CAR_FLAGS 31u

typedef struct P2eNetRaceCar {
    float position[3];  /* metres; the centre of its sphere, as IEEE 754 bits */
    float velocity[3];  /* metres a second */
    float yaw;          /* radians, within +-pi */
    int16_t up[3];      /* the ground it tilts with, 1/32767 */
    uint8_t lap;        /* laps completed */
    uint8_t checkpoint; /* the next one to cross */
    uint8_t place;      /* 1 leads */
    uint8_t flags;      /* P2E_NET_CAR_* */
    uint8_t serial;     /* changes when the car is put somewhere else */
    uint32_t finish_steps; /* 1/60 s since it first had control; 0 until it finished */
    uint32_t race_steps;   /* since it first had control, until it finished */
} P2eNetRaceCar;

typedef struct P2eNetRace {
    uint64_t scene_id;
    uint32_t next_tick;
    P2eNetMatchInfo match;
    uint8_t car_count; /* 1 to P2E_NET_RACE_CARS, in seat order, then the computer's */
    uint8_t laps;      /* the scene's, 1 to 99 */
    P2eNetRaceCar cars[P2E_NET_RACE_CARS];
} P2eNetRace;

/* Zero-initialize before filling. Fields absent for this kind must stay zero. */
typedef struct P2eNetPacket {
    uint64_t nonce, fingerprint;
    uint32_t session, sequence;
    P2eNetWindow ack;
    uint32_t server_tick;
    uint8_t kind, player_slot, simulation_hz, snapshot_hz, reason;
    union {
        P2eNetInput input;
        P2eNetSnapshot snapshot;
        P2eNetWorldSnapshot world;
        P2eNetParty party;
        P2eNetRace race;
    } game;
} P2eNetPacket;

/* Caller-owned, disjoint packet and byte buffers. Bytes may be unaligned.
 * Encode returns bytes written, decode returns 1 on success. Both return 0
 * and leave output unchanged on failure. Pass the complete datagram length
 * after ruling out transport truncation. Decode checks wire validity only. */
size_t p2e_net_encode(const P2eNetPacket *packet, uint8_t *data, size_t capacity);
int p2e_net_decode(P2eNetPacket *packet, const uint8_t *data, size_t length);

#ifdef __cplusplus
}
#endif
#endif
