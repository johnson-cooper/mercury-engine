#include "p2e/netplay.h"

#include <stdio.h>
#include <string.h>

/* The buttons INPUT carries (docs/NETWORK_PROTOCOL.md). */
#define BUTTONS 0xfcf9u

/* Forget the session and close its socket. */
static void drop(P2eNetPlay *play)
{
    if (play->in_session) play->host.close(play->host.context);
    memset(&play->session, 0, sizeof play->session);
    play->in_session = 0;
    play->joined = 0;
    play->waiting = 0;
    p2e_netarena_client_reset(play->arena);
}

void p2e_netplay_init(P2eNetPlay *play, P2eNetArenaClient *arena, P2eWorld *world,
                      const P2eNetPlayHost *host, uint64_t seed)
{
    if (!play || !arena || !world || !host) return;
    memset(play, 0, sizeof *play);
    play->host = *host;
    play->arena = arena;
    play->world = world;
    play->seed = seed;
    play->fingerprint = p2e_netarena_fingerprint(arena->link.pak);
    play->state = P2E_NETPLAY_STARTING;
}

void p2e_netplay_server(P2eNetPlay *play, const P2eUdpEndpoint *server)
{
    if (!play) return;
    drop(play);
    play->configured = server != NULL;
    if (server) play->server = *server;
    play->state = server ? P2E_NETPLAY_STARTING : P2E_NETPLAY_BAD_CONFIG;
}

/* A nonce no earlier attempt of this run had, and never zero. */
static uint64_t nonce(uint64_t seed, uint32_t attempt)
{
    uint64_t x = seed + (uint64_t)attempt * UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    x ^= x >> 31;
    return x ? x : 1;
}

static void connect(P2eNetPlay *play, uint64_t now_ms)
{
    ++play->attempts;
    play->in_session = 1;
    play->keepalive_ms = now_ms;
    /* A failed open or start leaves the session inactive: no server. */
    if (play->host.open(play->host.context))
        p2e_net_client_start(&play->session, &play->server, nonce(play->seed, play->attempts),
                             play->fingerprint, now_ms);
}

static void receive(P2eNetPlay *play, uint64_t now_ms)
{
    static uint8_t data[P2E_NET_MAX_BYTES];
    static P2eNetWorldSnapshot snapshot;
    P2eNetArenaClient *arena = play->arena;
    unsigned n;
    for (n = 0; n < P2E_NETPLAY_DRAIN; ++n) {
        P2eUdpEndpoint peer;
        size_t length = 0;
        P2eNetAction action;
        const int got = play->host.receive(play->host.context, &peer, data, &length);
        if (!got) break;
        if (got < 0) {
            ++play->dropped;
            continue;
        }
        ++play->datagrams;
        action = p2e_net_client_receive_world(&play->session, now_ms, &peer, data, length, &snapshot);
        if (action == P2E_NET_IGNORED) {
            ++play->dropped;
            continue;
        }
        play->heard_ms = now_ms;
        if (action != P2E_NET_DELIVERED) continue;
        /* Tick 0 is the server waiting for players: nothing to follow yet. */
        if (!arena->link.have_snapshot && !snapshot.next_tick) continue;
        p2e_netarena_client_snapshot(arena, play->world, &snapshot, &play->session.snapshot_ack);
    }
}

static P2eNetPlayState established(P2eNetPlay *play, uint64_t now_ms)
{
    P2eNetArenaClient *arena = play->arena;
    if (!play->joined) {
        play->joined = 1;
        play->heard_ms = now_ms;
    }
    p2e_netarena_client_slot(arena, play->world, play->session.player_slot);
    /* With nothing to send but silence, the server would forget this side. */
    if ((!arena->link.have_snapshot || arena->link.status != P2E_NETGAME_RUNNING) &&
        now_ms - play->keepalive_ms >= P2E_NETPLAY_KEEPALIVE_MS) {
        play->keepalive_ms = now_ms;
        p2e_net_client_keepalive(&play->session, now_ms, play->host.send, play->host.context);
    }
    if (arena->link.status == P2E_NETGAME_SCENE_CHANGED) return P2E_NETPLAY_SCENE_CHANGED;
    if (now_ms - play->heard_ms >= P2E_NETPLAY_QUIET_MS) return P2E_NETPLAY_SERVER_GONE;
    return arena->link.have_snapshot ? P2E_NETPLAY_PLAYING : P2E_NETPLAY_WAITING;
}

static P2eNetPlayState decide(P2eNetPlay *play, uint64_t now_ms, const P2eNetPlayFacts *facts)
{
    const int link_returned = facts->link_up && !play->link_up;
    play->link_up = facts->link_up != 0;
    if (!play->configured) return P2E_NETPLAY_BAD_CONFIG;
    if (facts->adapter == P2E_NETPLAY_ADAPTER_FAILED) return P2E_NETPLAY_NO_ADAPTER;
    if (facts->adapter != P2E_NETPLAY_ADAPTER_READY) return P2E_NETPLAY_STARTING;
    if (!facts->link_up) {
        play->waiting = 0; /* the address wait starts again with the link */
        return P2E_NETPLAY_NO_LINK;
    }
    if (!play->in_session) {
        if (facts->address != P2E_NETPLAY_ADDRESS_READY) {
            if (!play->waiting) {
                play->waiting = 1;
                play->address_ms = now_ms;
            }
            return facts->address == P2E_NETPLAY_ADDRESS_FAILED ||
                           now_ms - play->address_ms >= P2E_NETPLAY_ADDRESS_MS
                       ? P2E_NETPLAY_NO_ADDRESS : P2E_NETPLAY_ADDRESS;
        }
        play->waiting = 0;
        connect(play, now_ms);
    }
    /* A link that comes back gets the quiet time again to hear the server. */
    if (link_returned && play->joined) play->heard_ms = now_ms;
    /* An inactive session has no socket to read. */
    if (play->session.phase != P2E_NET_INACTIVE) receive(play, now_ms);
    p2e_net_client_poll(&play->session, now_ms, play->host.send, play->host.context);
    switch (play->session.phase) {
    case P2E_NET_WAIT_WELCOME:
    case P2E_NET_WAIT_ACK:
        return P2E_NETPLAY_CONNECTING;
    case P2E_NET_ESTABLISHED:
        return established(play, now_ms);
    case P2E_NET_REJECTED:
        return play->session.reason == P2E_NET_CONTENT_MISMATCH ? P2E_NETPLAY_REJECTED_CONTENT
                                                                : P2E_NETPLAY_REJECTED_FULL;
    default:
        return play->joined ? P2E_NETPLAY_SERVER_GONE : P2E_NETPLAY_NO_SERVER;
    }
}

P2eNetPlayState p2e_netplay_frame(P2eNetPlay *play, uint64_t now_ms, const P2eNetPlayFacts *facts)
{
    if (!play || !facts) return P2E_NETPLAY_STARTING;
    play->state = (uint8_t)decide(play, now_ms, facts);
    return (P2eNetPlayState)play->state;
}

static int16_t axis(int16_t value) { return value == INT16_MIN ? -32767 : value; }

void p2e_netplay_tick(P2eNetPlay *play, uint64_t now_ms, const P2eNetInputSample *held)
{
    P2eNetInputSample sample;
    if (!play || !held) return;
    sample.buttons = (uint16_t)(held->buttons & BUTTONS);
    sample.left_x = axis(held->left_x);
    sample.left_y = axis(held->left_y);
    sample.right_x = axis(held->right_x);
    sample.right_y = axis(held->right_y);
    /* Sent while the session stands, also while the server is quiet: this is
     * what keeps its slot. Before the first snapshot nothing is sent. */
    if (play->in_session && play->link_up && play->session.phase == P2E_NET_ESTABLISHED)
        p2e_netarena_client_send(play->arena, play->world, &play->session, now_ms, &sample, play->host.send,
                                 play->host.context);
    p2e_netarena_client_tick(play->arena, play->world);
}

int p2e_netplay_retryable(P2eNetPlayState state)
{
    switch (state) {
    case P2E_NETPLAY_BAD_CONFIG:
    case P2E_NETPLAY_NO_LINK:
    case P2E_NETPLAY_NO_ADDRESS:
    case P2E_NETPLAY_NO_SERVER:
    case P2E_NETPLAY_REJECTED_CONTENT:
    case P2E_NETPLAY_REJECTED_FULL:
    case P2E_NETPLAY_SERVER_GONE:
    case P2E_NETPLAY_SCENE_CHANGED:
        return 1;
    default:
        return 0;
    }
}

unsigned p2e_netplay_retry(P2eNetPlay *play)
{
    unsigned asks = 0;
    if (!play || !p2e_netplay_retryable((P2eNetPlayState)play->state)) return 0;
    if (play->state == P2E_NETPLAY_BAD_CONFIG) asks = P2E_NETPLAY_READ_CONFIG;
    if (play->state == P2E_NETPLAY_NO_ADDRESS) asks = P2E_NETPLAY_RESTART_ADDRESS;
    drop(play);
    play->state = P2E_NETPLAY_STARTING;
    return asks;
}

const char *p2e_netplay_name(P2eNetPlayState state)
{
    static const char *const names[P2E_NETPLAY_STATES] = {
        "starting", "no-adapter", "bad-config", "no-link", "address", "no-address", "connecting",
        "no-server", "rejected-content", "rejected-full", "waiting", "playing", "server-gone",
        "scene-changed"};
    return (unsigned)state < P2E_NETPLAY_STATES ? names[state] : "unknown";
}

unsigned p2e_netplay_message(const P2eNetPlay *play, const char *detail,
                             char lines[P2E_NETPLAY_LINES][P2E_NETPLAY_LINE])
{
    static const char again[] = "PRESS START TO TRY AGAIN";
    const char *first = NULL, *second = NULL;
    char server[P2E_NETPLAY_LINE];
    unsigned n = 0;
    if (!play || !lines) return 0;
    snprintf(server, sizeof server, "SERVER %u.%u.%u.%u PORT %u", play->server.address[0],
             play->server.address[1], play->server.address[2], play->server.address[3],
             (unsigned)play->server.port);
    switch (play->state) {
    case P2E_NETPLAY_STARTING: first = "STARTING THE NETWORK ADAPTER"; break;
    case P2E_NETPLAY_NO_ADAPTER:
        first = "NO NETWORK ADAPTER";
        second = "FIT THE ADAPTER AND RESTART THE CONSOLE";
        break;
    case P2E_NETPLAY_BAD_CONFIG:
        first = "NETWORK.CFG CANNOT BE USED";
        second = detail;
        break;
    case P2E_NETPLAY_NO_LINK:
        first = "NO NETWORK LINK";
        second = "CHECK THE CABLE";
        break;
    case P2E_NETPLAY_ADDRESS: first = "GETTING AN ADDRESS"; break;
    case P2E_NETPLAY_NO_ADDRESS: first = "NO ADDRESS FROM DHCP"; break;
    case P2E_NETPLAY_CONNECTING: first = "CONNECTING"; second = server; break;
    case P2E_NETPLAY_NO_SERVER: first = "NO ANSWER FROM THE SERVER"; second = server; break;
    case P2E_NETPLAY_REJECTED_CONTENT:
        first = "THE SERVER REFUSED THIS GAME";
        second = "IT RUNS OTHER GAME DATA";
        break;
    case P2E_NETPLAY_REJECTED_FULL: first = "THE SERVER IS FULL"; second = server; break;
    case P2E_NETPLAY_WAITING: first = "CONNECTED"; second = "WAITING FOR THE OTHER PLAYERS"; break;
    case P2E_NETPLAY_SERVER_GONE: first = "THE SERVER STOPPED ANSWERING"; second = server; break;
    case P2E_NETPLAY_SCENE_CHANGED: first = "THE SERVER CHANGED SCENE"; break;
    default: return 0; /* playing */
    }
    snprintf(lines[n++], P2E_NETPLAY_LINE, "%s", first);
    if (second) snprintf(lines[n++], P2E_NETPLAY_LINE, "%s", second);
    if (p2e_netplay_retryable((P2eNetPlayState)play->state)) snprintf(lines[n++], P2E_NETPLAY_LINE, "%s", again);
    return n;
}
