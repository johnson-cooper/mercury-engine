/* Mercury 2.0 datagrams. See docs/NETWORK_PROTOCOL.md for the wire format. */
#ifndef P2E_NET_H
#define P2E_NET_H

#include <stddef.h>
#include <stdint.h>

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
    P2E_NET_WORLD_SNAPSHOT = 8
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
    uint8_t actor_count;  /* 1..P2E_NET_WORLD_ACTORS entries of `actors` */
    P2eNetWorldActor actors[P2E_NET_WORLD_ACTORS]; /* slot order */
    int32_t var[P2E_NET_WORLD_VARS];
    uint8_t count;        /* entries of `entities`, by rising index */
    P2eNetWorldEntity entities[P2E_NET_WORLD_ENTITIES];
} P2eNetWorldSnapshot;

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
