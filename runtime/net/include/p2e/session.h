/* Mercury 2.0 handshake and game message delivery for controlled peers. No
 * authentication or socket I/O. */
#ifndef P2E_SESSION_H
#define P2E_SESSION_H

#include "p2e/net.h"
#include "p2e/udp.h"

#ifdef __cplusplus
extern "C" {
#endif

#define P2E_NET_MAX_SLOTS 16u
#define P2E_NET_MAX_TRIES 5u
#define P2E_NET_RETRY_MS 250u /* doubles after each retry */
#define P2E_NET_PHASE_MS 5000u /* separately for HELLO and READY */
#define P2E_NET_PENDING_MS 10000u
#define P2E_NET_IDLE_MS 15000u

/* All state belongs to a single caller. Inspect fields but modify only
 * through this API. Supply monotonic milliseconds, complete datagrams after
 * truncation checks, and a nonblocking send that returns nonzero only when
 * it accepted the entire datagram. Copy before returning, never reenter.
 * Failed sends consume an attempt but no sequence number. */
typedef int (*P2eNetSend)(void *context, const P2eUdpEndpoint *peer,
                          const uint8_t *data, size_t length);

typedef enum P2eNetAction {
    P2E_NET_IGNORED, /* no send due, invalid arguments, or dropped input */
    P2E_NET_CONSUMED, /* accepted without reply */
    P2E_NET_SENT,
    P2E_NET_SEND_FAILED,
    P2E_NET_DELIVERED /* a game message was accepted and copied to the caller */
} P2eNetAction;

typedef enum P2eNetPhase {
    P2E_NET_INACTIVE,
    P2E_NET_WAIT_WELCOME,
    P2E_NET_WAIT_ACK,
    P2E_NET_ESTABLISHED,
    P2E_NET_REJECTED,
    P2E_NET_EXPIRED
} P2eNetPhase;

typedef struct P2eNetClient {
    uint64_t nonce, fingerprint, phase_ms, last_try_ms;
    P2eNetWindow received;
    uint32_t session, server_tick, next_sequence;
    P2eUdpEndpoint peer;
    uint8_t player_slot, simulation_hz, snapshot_hz;
    uint8_t phase, reason, tries, hello_sent;
    uint8_t sequence_wrapped; /* has sent UINT32_MAX at least once */
    P2eNetWindow snapshot_ack; /* ACK of the last delivered SNAPSHOT */
} P2eNetClient;

/* Begin a new attempt with a fresh nonzero nonce. Both initializers return
 * zero on invalid configuration and leave the destination unchanged. */
int p2e_net_client_start(P2eNetClient *client, const P2eUdpEndpoint *peer,
                         uint64_t nonce, uint64_t fingerprint, uint64_t now_ms);
/* Poll immediately after start and WELCOME, and regularly through idle
 * expiry. Emits at most one datagram per call. Inspect phase for timeout. */
P2eNetAction p2e_net_client_poll(P2eNetClient *client, uint64_t now_ms,
                                 P2eNetSend send, void *context);
/* Handshake traffic only: game messages are ignored and leave no trace. */
P2eNetAction p2e_net_client_receive(P2eNetClient *client, uint64_t now_ms,
                                    const P2eUdpEndpoint *peer, const uint8_t *data, size_t length);
/* The same, and also accepts SNAPSHOT from an established server: after the
 * endpoint, session, phase, direction, ACK-head and receive-window checks it
 * refreshes the idle deadline, fills *snapshot and returns P2E_NET_DELIVERED.
 * *snapshot and client->snapshot_ack are written only then. The caller still
 * judges the snapshot's contents. */
P2eNetAction p2e_net_client_receive_snapshot(P2eNetClient *client, uint64_t now_ms,
                                             const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                             P2eNetSnapshot *snapshot);
/* As p2e_net_client_receive_snapshot, for WORLD_SNAPSHOT. */
P2eNetAction p2e_net_client_receive_world(P2eNetClient *client, uint64_t now_ms,
                                          const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                          P2eNetWorldSnapshot *world);
/* The same, for PARTY_SNAPSHOT. */
P2eNetAction p2e_net_client_receive_party(P2eNetClient *client, uint64_t now_ms,
                                          const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                          P2eNetParty *party);
/* The same, for RACE_SNAPSHOT. */
P2eNetAction p2e_net_client_receive_race(P2eNetClient *client, uint64_t now_ms, const P2eUdpEndpoint *peer,
                                         const uint8_t *data, size_t length, P2eNetRace *race);
/* Send one INPUT once established: fills session, sequence and ACK. The
 * sequence advances only when the send is accepted. P2E_NET_IGNORED if the
 * session is not established or has idled out, or an argument is missing;
 * P2E_NET_SEND_FAILED also for input the codec refuses. */
P2eNetAction p2e_net_client_send(P2eNetClient *client, uint64_t now_ms, const P2eNetInput *input,
                                 P2eNetSend send, void *context);
/* Send one ACK_ONLY once established, for a client with nothing else to say:
 * the server drops a silent one after P2E_NET_IDLE_MS. As p2e_net_client_send
 * otherwise. */
P2eNetAction p2e_net_client_keepalive(P2eNetClient *client, uint64_t now_ms,
                                      P2eNetSend send, void *context);

typedef struct P2eNetSlot {
    uint64_t nonce, last_ms;
    uint32_t session, server_tick, next_sequence; /* session zero means free */
    P2eNetWindow received;
    P2eNetWindow input_ack; /* ACK of the last delivered INPUT */
    P2eUdpEndpoint peer;
    uint8_t established, sequence_wrapped; /* has sent UINT32_MAX at least once */
} P2eNetSlot;

typedef struct P2eNetServer {
    P2eNetSlot slots[P2E_NET_MAX_SLOTS];
    uint64_t fingerprint;
    uint32_t next_session;
    /* A silent established slot is freed after this many ms: 0, which init
     * leaves, means P2E_NET_IDLE_MS. A game may set it after init. */
    uint32_t idle_ms;
    /* What makes the session IDs that hold no seat this run's own: 0, which
     * init leaves, works, and a host sets something that changes between runs. */
    uint64_t secret;
    uint8_t capacity, simulation_hz, snapshot_hz;
    uint8_t next_offer; /* the half-open seat offered last, plus one */
} P2eNetServer;

int p2e_net_server_init(P2eNetServer *server, unsigned capacity, uint64_t fingerprint,
                        unsigned simulation_hz, unsigned snapshot_hz);
/* Sweep regularly even without traffic. Receive also enforces deadlines
 * before processing input. Only a matching HELLO can reuse an expired slot. */
void p2e_net_server_expire(P2eNetServer *server, uint64_t now_ms);
/* tick is sampled only at allocation. A failed WELCOME or ACK send leaves
 * the accepted HELLO or READY in force, so the client can retry.
 *
 * A HELLO reserves a seat until READY, or for P2E_NET_PENDING_MS. When such
 * half-open reservations hold every seat that nobody sits in, a further HELLO
 * is still welcomed, but nothing is kept for it: its session ID is derived from
 * the endpoint, the seat offered and the time, and a READY that brings it back
 * within P2E_NET_PENDING_MS takes that seat from the reservation. So HELLOs
 * alone, however many, keep nobody out. REJECT says that every seat is taken. */
P2eNetAction p2e_net_server_receive(P2eNetServer *server, uint64_t now_ms, uint32_t tick,
                                    const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                    P2eNetSend send, void *context);
/* The same, and also accepts INPUT from an established slot under the same
 * checks: it refreshes the slot's idle deadline, sets *slot and *input and
 * returns P2E_NET_DELIVERED. They are written only then. */
P2eNetAction p2e_net_server_receive_input(P2eNetServer *server, uint64_t now_ms, uint32_t tick,
                                          const P2eUdpEndpoint *peer, const uint8_t *data, size_t length,
                                          P2eNetSend send, void *context,
                                          unsigned *slot, P2eNetInput *input);
/* Send one SNAPSHOT to an established, live slot, as p2e_net_client_send. */
P2eNetAction p2e_net_server_send(P2eNetServer *server, uint64_t now_ms, unsigned slot,
                                 const P2eNetSnapshot *snapshot, P2eNetSend send, void *context);
/* The same for WORLD_SNAPSHOT. */
P2eNetAction p2e_net_server_send_world(P2eNetServer *server, uint64_t now_ms, unsigned slot,
                                       const P2eNetWorldSnapshot *world, P2eNetSend send, void *context);

/* The same for PARTY_SNAPSHOT. */
P2eNetAction p2e_net_server_send_party(P2eNetServer *server, uint64_t now_ms, unsigned slot,
                                       const P2eNetParty *party, P2eNetSend send, void *context);
/* The same for RACE_SNAPSHOT. */
P2eNetAction p2e_net_server_send_race(P2eNetServer *server, uint64_t now_ms, unsigned slot, const P2eNetRace *race,
                                      P2eNetSend send, void *context);

#ifdef __cplusplus
}
#endif
#endif
