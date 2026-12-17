#include "p2e/netmatch.h"

#include <stdio.h>
#include <string.h>

static unsigned count_bits(unsigned mask)
{
    unsigned n = 0;
    while (mask) {
        n += mask & 1u;
        mask >>= 1;
    }
    return n;
}

static unsigned seat_mask(const P2eNetMatchConfig *config) { return (1u << config->seats) - 1u; }

int p2e_netmatch_init(P2eNetMatch *match, const P2eNetMatchConfig *config)
{
    P2eNetMatchConfig c;
    if (!match || !config) return 0;
    c = *config;
    if (!c.min_players) c.min_players = c.seats;
    if (c.seats < 1 || c.seats > P2E_NETMATCH_SEATS || c.min_players > c.seats || c.maps < 1 ||
        c.maps > P2E_NETMATCH_MAPS || c.ready_required > 1 || c.countdown_ticks < 1 ||
        c.countdown_ticks > P2E_NETMATCH_MAX_TICKS || c.results_ticks < 1 || c.results_ticks > P2E_NETMATCH_MAX_TICKS ||
        c.join_ticks > P2E_NETMATCH_MAX_TICKS || c.limit_ticks > P2E_NETMATCH_MAX_TICKS)
        return 0;
    memset(match, 0, sizeof *match);
    match->config = c;
    return 1;
}

static void to_waiting(P2eNetMatch *m)
{
    m->state = P2E_NETMATCH_WAITING;
    m->ready = 0;
    m->waited = 0;
    m->left = 0;
}

unsigned p2e_netmatch_tick(P2eNetMatch *m, unsigned seated, unsigned ready_held, int game_over)
{
    unsigned events = 0, edges, count;
    if (!m) return 0;
    seated &= seat_mask(&m->config);
    ready_held &= seated;
    edges = ready_held & ~(unsigned)m->held;
    m->held = (uint8_t)ready_held;
    m->seated = (uint8_t)seated;
    m->ready &= (uint8_t)seated; /* a seat that left is not ready any more */
    count = count_bits(seated);

    switch (m->state) {
    case P2E_NETMATCH_WAITING:
        m->waited = count >= m->config.min_players ? m->waited + 1u : 0u;
        if (count >= m->config.min_players &&
            (count == m->config.seats || m->waited > m->config.join_ticks)) {
            m->ready = 0;
            m->waited = 0;
            if (m->config.ready_required) {
                m->state = P2E_NETMATCH_READY;
            } else {
                m->state = P2E_NETMATCH_COUNTDOWN;
                m->left = m->config.countdown_ticks;
                m->locked = (uint8_t)seated;
            }
        }
        break;
    case P2E_NETMATCH_READY:
        m->ready |= (uint8_t)edges;
        if (count < m->config.min_players) to_waiting(m);
        else if (m->ready == seated) {
            m->state = P2E_NETMATCH_COUNTDOWN;
            m->left = m->config.countdown_ticks;
            m->locked = (uint8_t)seated;
        }
        break;
    case P2E_NETMATCH_COUNTDOWN:
        if ((seated & m->locked) != m->locked || count < m->config.min_players) {
            /* Somebody left: it stops, and starts again from its full length. */
            to_waiting(m);
            ++m->cancelled;
            events |= P2E_NETMATCH_CANCELLED;
        } else if (m->config.ready_required && m->ready != seated) {
            /* Someone came in who has not said they are ready. */
            m->state = P2E_NETMATCH_READY;
            m->left = 0;
            ++m->cancelled;
            events |= P2E_NETMATCH_CANCELLED;
        } else if (--m->left == 0) {
            m->state = P2E_NETMATCH_PLAYING;
            m->left = m->config.limit_ticks;
            ++m->number;
            events |= P2E_NETMATCH_BEGIN;
        }
        break;
    case P2E_NETMATCH_PLAYING:
        if (game_over) {
            events |= P2E_NETMATCH_FINISH;
        } else if (m->config.limit_ticks && --m->left == 0) {
            events |= P2E_NETMATCH_FINISH | P2E_NETMATCH_TIME_UP;
            ++m->timed_out;
        } else if (!seated) {
            /* Nobody is left to play: back to the lobby, the same map again. */
            to_waiting(m);
            ++m->abandoned;
            events |= P2E_NETMATCH_ABANDONED | P2E_NETMATCH_LOAD_MAP;
        }
        if (events & P2E_NETMATCH_FINISH) {
            m->state = P2E_NETMATCH_RESULTS;
            m->left = m->config.results_ticks;
            ++m->finished;
        }
        break;
    default: /* RESULTS */
        if (--m->left == 0) {
            m->map = (uint8_t)((m->map + 1u) % m->config.maps);
            to_waiting(m);
            events |= P2E_NETMATCH_LOAD_MAP;
        }
        break;
    }
    return events;
}

void p2e_netmatch_info(const P2eNetMatch *m, P2eNetMatchInfo *info)
{
    uint32_t seconds = 0;
    if (!m || !info) return;
    if (m->state == P2E_NETMATCH_COUNTDOWN || m->state == P2E_NETMATCH_RESULTS ||
        (m->state == P2E_NETMATCH_PLAYING && m->config.limit_ticks))
        seconds = (m->left + P2E_NETMATCH_HZ - 1u) / P2E_NETMATCH_HZ;
    info->state = m->state;
    info->seated = m->seated;
    info->ready = m->state == P2E_NETMATCH_READY ? m->ready : 0u;
    info->seats = m->config.seats;
    info->seconds = (uint16_t)(seconds > 0xffffu ? 0xffffu : seconds);
}

const char *p2e_netmatch_state_name(unsigned state)
{
    static const char *const names[P2E_NETMATCH_STATES] = {"waiting", "ready", "countdown", "playing", "results"};
    return state < P2E_NETMATCH_STATES ? names[state] : "unknown";
}

void p2e_netmatch_text(const P2eNetMatchInfo *info, unsigned seat, char *line, unsigned size)
{
    if (!line || !size) return;
    line[0] = 0;
    if (!info) return;
    switch (info->state) {
    case P2E_NETMATCH_WAITING:
        snprintf(line, size, "WAITING FOR PLAYERS  %u OF %u", count_bits(info->seated), (unsigned)info->seats);
        break;
    case P2E_NETMATCH_READY:
        if (seat < P2E_NETMATCH_SEATS && ((info->ready >> seat) & 1u))
            snprintf(line, size, "READY  WAITING FOR THE OTHERS  %u OF %u", count_bits(info->ready),
                     count_bits(info->seated));
        else
            snprintf(line, size, "PRESS START WHEN READY  %u OF %u", count_bits(info->ready), count_bits(info->seated));
        break;
    case P2E_NETMATCH_COUNTDOWN: snprintf(line, size, "MATCH STARTS IN %u", (unsigned)info->seconds); break;
    case P2E_NETMATCH_PLAYING:
        if (info->seconds) snprintf(line, size, "TIME %u:%02u", info->seconds / 60u, info->seconds % 60u);
        break;
    case P2E_NETMATCH_RESULTS: snprintf(line, size, "RESULTS  NEXT MATCH IN %u", (unsigned)info->seconds); break;
    default: break;
    }
    line[size - 1u] = 0;
}
