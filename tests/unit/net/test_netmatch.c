/* The match lifecycle (p2e/netmatch.h): every state, every way out of it, and
 * the bounds. No clock: a tick is one call. */
#include <stdio.h>
#include <string.h>

#include "p2e/netmatch.h"

static int failures;

#define CHECK(condition)                                                    \
    do {                                                                    \
        if (!(condition)) {                                                 \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                     \
        }                                                                   \
    } while (0)

enum { S0 = 1, S1 = 2, S2 = 4, S3 = 8 };

static P2eNetMatchConfig config(unsigned seats, unsigned ready, unsigned maps)
{
    P2eNetMatchConfig c;
    memset(&c, 0, sizeof c);
    c.seats = (uint8_t)seats;
    c.ready_required = (uint8_t)ready;
    c.maps = (uint8_t)maps;
    c.countdown_ticks = 3 * 60;
    c.results_ticks = 5 * 60;
    return c;
}

/* `ticks` ticks with the same input; the events of all of them. */
static unsigned run(P2eNetMatch *m, unsigned ticks, unsigned seated, unsigned ready, int over)
{
    unsigned events = 0;
    while (ticks--) events |= p2e_netmatch_tick(m, seated, ready, over);
    return events;
}

static unsigned state(const P2eNetMatch *m)
{
    P2eNetMatchInfo info;
    p2e_netmatch_info(m, &info);
    return info.state;
}

static void bounds(void)
{
    P2eNetMatch m, before;
    P2eNetMatchConfig c = config(2, 0, 1);
    memset(&m, 0x5a, sizeof m);
    before = m;
    CHECK(p2e_netmatch_init(&m, &c));
    CHECK(m.config.min_players == 2 && state(&m) == P2E_NETMATCH_WAITING && m.map == 0 && !m.number);
    /* Each limit is refused and leaves the match alone. */
    memset(&m, 0x5a, sizeof m);
    before = m;
#define REFUSE(field, value)                         \
    do {                                             \
        P2eNetMatchConfig bad = config(2, 0, 1);     \
        bad.field = (value);                         \
        CHECK(!p2e_netmatch_init(&m, &bad));         \
        CHECK(!memcmp(&m, &before, sizeof m));       \
    } while (0)
    REFUSE(seats, 0);
    REFUSE(seats, 5);
    REFUSE(min_players, 3);
    REFUSE(maps, 0);
    REFUSE(maps, 9);
    REFUSE(ready_required, 2);
    REFUSE(countdown_ticks, 0);
    REFUSE(countdown_ticks, P2E_NETMATCH_MAX_TICKS + 1);
    REFUSE(results_ticks, 0);
    REFUSE(results_ticks, P2E_NETMATCH_MAX_TICKS + 1);
    REFUSE(join_ticks, P2E_NETMATCH_MAX_TICKS + 1);
    REFUSE(limit_ticks, P2E_NETMATCH_MAX_TICKS + 1);
    CHECK(!p2e_netmatch_init(NULL, &c) && !p2e_netmatch_init(&m, NULL));
    c = config(4, 0, 8);
    c.limit_ticks = c.join_ticks = P2E_NETMATCH_MAX_TICKS;
    CHECK(p2e_netmatch_init(&m, &c));
    CHECK(p2e_netmatch_tick(NULL, 0, 0, 0) == 0);
}

/* Without a ready check: seats fill, the countdown runs its length, play,
 * results, then the next map of the rotation. */
static void lifecycle(void)
{
    P2eNetMatch m;
    P2eNetMatchInfo info;
    P2eNetMatchConfig c = config(2, 0, 2);
    unsigned events;
    CHECK(p2e_netmatch_init(&m, &c));
    CHECK(run(&m, 100, 0, 0, 0) == 0 && state(&m) == P2E_NETMATCH_WAITING);
    CHECK(run(&m, 100, S0, 0, 0) == 0 && state(&m) == P2E_NETMATCH_WAITING); /* one of two */
    p2e_netmatch_info(&m, &info);
    CHECK(info.seated == S0 && info.seconds == 0);

    /* The second player completes the roster: the countdown begins at once. */
    CHECK(p2e_netmatch_tick(&m, S0 | S1, 0, 0) == 0 && state(&m) == P2E_NETMATCH_COUNTDOWN);
    p2e_netmatch_info(&m, &info);
    CHECK(info.seconds == 3 && info.seated == (S0 | S1));
    /* The tick that began it does not count: 180 ticks follow, the last of them starts play. */
    events = run(&m, 179, S0 | S1, 0, 0);
    CHECK(events == 0 && state(&m) == P2E_NETMATCH_COUNTDOWN);
    p2e_netmatch_info(&m, &info);
    CHECK(info.seconds == 1);
    events = p2e_netmatch_tick(&m, S0 | S1, 0, 0);
    CHECK(events == P2E_NETMATCH_BEGIN && state(&m) == P2E_NETMATCH_PLAYING && m.number == 1);
    CHECK(run(&m, 5000, S0 | S1, 0, 0) == 0 && state(&m) == P2E_NETMATCH_PLAYING);
    p2e_netmatch_info(&m, &info);
    CHECK(info.seconds == 0); /* no time limit */

    /* The game ends it. */
    events = p2e_netmatch_tick(&m, S0 | S1, 0, 1);
    CHECK(events == P2E_NETMATCH_FINISH && state(&m) == P2E_NETMATCH_RESULTS && m.finished == 1);
    p2e_netmatch_info(&m, &info);
    CHECK(info.seconds == 5);
    CHECK(run(&m, 299, S0 | S1, 0, 1) == 0 && state(&m) == P2E_NETMATCH_RESULTS);
    events = p2e_netmatch_tick(&m, S0 | S1, 0, 1);
    CHECK(events == P2E_NETMATCH_LOAD_MAP && m.map == 1 && state(&m) == P2E_NETMATCH_WAITING);
    /* The next match, on the second map, then the first again. */
    CHECK(run(&m, 1, S0 | S1, 0, 0) == 0 && state(&m) == P2E_NETMATCH_COUNTDOWN);
    CHECK(run(&m, 180, S0 | S1, 0, 0) == P2E_NETMATCH_BEGIN && m.number == 2);
    CHECK(p2e_netmatch_tick(&m, S0 | S1, 0, 1) == P2E_NETMATCH_FINISH);
    CHECK(run(&m, 300, S0 | S1, 0, 0) == P2E_NETMATCH_LOAD_MAP && m.map == 0);

    /* One map repeats. */
    c = config(1, 0, 1);
    CHECK(p2e_netmatch_init(&m, &c));
    CHECK(run(&m, 1, S0, 0, 0) == 0);
    CHECK(run(&m, 180, S0, 0, 0) == P2E_NETMATCH_BEGIN);
    CHECK(p2e_netmatch_tick(&m, S0, 0, 1) == P2E_NETMATCH_FINISH);
    CHECK(run(&m, 300, S0, 0, 0) == P2E_NETMATCH_LOAD_MAP && m.map == 0 && m.number == 1);
}

/* Ready is the rising edge of a button of a seated seat, during the check. */
static void ready_check(void)
{
    P2eNetMatch m;
    P2eNetMatchInfo info;
    P2eNetMatchConfig c = config(3, 1, 1);
    c.min_players = 2;
    CHECK(p2e_netmatch_init(&m, &c));
    CHECK(run(&m, 10, S0, S0, 0) == 0 && state(&m) == P2E_NETMATCH_WAITING);
    /* The button was already down when the check began: it counts only after a release. */
    CHECK(run(&m, 1, S0 | S1 | S2, S0, 0) == 0 && state(&m) == P2E_NETMATCH_READY);
    p2e_netmatch_info(&m, &info);
    CHECK(info.ready == 0);
    CHECK(run(&m, 30, S0 | S1 | S2, S0, 0) == 0);
    p2e_netmatch_info(&m, &info);
    CHECK(info.ready == 0 && info.state == P2E_NETMATCH_READY);
    run(&m, 1, S0 | S1 | S2, 0, 0);
    run(&m, 1, S0 | S1 | S2, S0, 0);
    p2e_netmatch_info(&m, &info);
    CHECK(info.ready == S0);
    /* Releasing does not unready; a seat that is not seated cannot ready; bits past the seats are nothing. */
    run(&m, 5, S0 | S1 | S2, 0, 0);
    run(&m, 1, S0 | S1 | S2, 0xf0, 0);
    p2e_netmatch_info(&m, &info);
    CHECK(info.ready == S0 && info.state == P2E_NETMATCH_READY);
    /* A seat that leaves is not counted: the two who are left both ready. */
    run(&m, 1, S0 | S1, S1, 0); /* S2 gone; S1 presses */
    CHECK(state(&m) == P2E_NETMATCH_COUNTDOWN);
    p2e_netmatch_info(&m, &info);
    CHECK(info.seconds == 3);

    /* A joiner during the countdown has not said ready: back to the check. */
    {
        const unsigned events = p2e_netmatch_tick(&m, S0 | S1 | S2, 0, 0);
        CHECK(events == P2E_NETMATCH_CANCELLED && state(&m) == P2E_NETMATCH_READY && m.cancelled == 1);
        p2e_netmatch_info(&m, &info);
        CHECK(info.ready == (S0 | S1));
        run(&m, 1, S0 | S1 | S2, S0 | S1, 0); /* held, not pressed */
        CHECK(state(&m) == P2E_NETMATCH_READY);
        run(&m, 1, S0 | S1 | S2, S0 | S1 | S2, 0);
        CHECK(state(&m) == P2E_NETMATCH_COUNTDOWN);
    }
    /* Everyone leaving the check returns to waiting; a seat that returns is not ready any more. */
    CHECK(p2e_netmatch_init(&m, &c));
    run(&m, 1, S0 | S1 | S2, 0, 0);
    CHECK(state(&m) == P2E_NETMATCH_READY);
    run(&m, 1, S0 | S1 | S2, S2, 0);
    run(&m, 1, S0 | S1, 0, 0);
    run(&m, 1, S0 | S1 | S2, 0, 0);
    p2e_netmatch_info(&m, &info);
    CHECK(info.state == P2E_NETMATCH_READY && info.ready == 0);
    run(&m, 1, S0, 0, 0); /* fewer than the minimum of two */
    CHECK(state(&m) == P2E_NETMATCH_WAITING);
}

/* A player who leaves during the countdown stops it. */
static void leaving(void)
{
    P2eNetMatch m;
    P2eNetMatchInfo info;
    P2eNetMatchConfig c = config(3, 0, 1);
    unsigned events;
    c.min_players = 2;
    CHECK(p2e_netmatch_init(&m, &c));
    run(&m, 1, S0 | S1 | S2, 0, 0);
    CHECK(state(&m) == P2E_NETMATCH_COUNTDOWN);
    run(&m, 100, S0 | S1 | S2, 0, 0);
    /* One of three leaves: two is enough to play, but the countdown stops. */
    events = p2e_netmatch_tick(&m, S0 | S1, 0, 0);
    CHECK(events == P2E_NETMATCH_CANCELLED && state(&m) == P2E_NETMATCH_WAITING && m.cancelled == 1);
    /* The two who are left have the minimum and nobody is awaited (no join wait): it starts again in full. */
    run(&m, 1, S0 | S1, 0, 0);
    CHECK(state(&m) == P2E_NETMATCH_COUNTDOWN);
    p2e_netmatch_info(&m, &info);
    CHECK(info.seconds == 3);
    /* Below the minimum: waiting. */
    events = p2e_netmatch_tick(&m, S0, 0, 0);
    CHECK(events == P2E_NETMATCH_CANCELLED && state(&m) == P2E_NETMATCH_WAITING);
    run(&m, 60, S0, 0, 0);
    CHECK(state(&m) == P2E_NETMATCH_WAITING);

    /* The one who leaves while playing does not end it; the last to leave does, with the same map again. */
    run(&m, 1, S0 | S1, 0, 0);
    CHECK(run(&m, 190, S0 | S1, 0, 0) == P2E_NETMATCH_BEGIN && state(&m) == P2E_NETMATCH_PLAYING);
    CHECK(run(&m, 600, S0, 0, 0) == 0 && state(&m) == P2E_NETMATCH_PLAYING);
    CHECK(run(&m, 600, S0 | S2, 0, 0) == 0 && state(&m) == P2E_NETMATCH_PLAYING); /* a late joiner */
    p2e_netmatch_info(&m, &info);
    CHECK(info.seated == (S0 | S2));
    events = p2e_netmatch_tick(&m, 0, 0, 0);
    CHECK(events == (P2E_NETMATCH_ABANDONED | P2E_NETMATCH_LOAD_MAP) && state(&m) == P2E_NETMATCH_WAITING);
    CHECK(m.abandoned == 1 && m.map == 0 && m.finished == 0);
}

/* The results go on while seats change; the next match counts whoever is seated then. */
static void between(void)
{
    P2eNetMatch m;
    P2eNetMatchConfig c = config(2, 0, 2);
    CHECK(p2e_netmatch_init(&m, &c));
    run(&m, 1, S0 | S1, 0, 0);
    run(&m, 180, S0 | S1, 0, 0);
    CHECK(p2e_netmatch_tick(&m, S0 | S1, 0, 1) == P2E_NETMATCH_FINISH);
    /* Everybody leaves during the results, one joins: the results run their length and no more. */
    CHECK(run(&m, 299, 0, 0, 0) == 0 && state(&m) == P2E_NETMATCH_RESULTS);
    CHECK(p2e_netmatch_tick(&m, S1, 0, 0) == P2E_NETMATCH_LOAD_MAP && m.map == 1);
    CHECK(run(&m, 500, S1, 0, 0) == 0 && state(&m) == P2E_NETMATCH_WAITING);
    run(&m, 1, S0 | S1, 0, 0);
    CHECK(state(&m) == P2E_NETMATCH_COUNTDOWN);
}

/* A time limit ends play; waiting for the rest of the roster is bounded. */
static void clocks(void)
{
    P2eNetMatch m;
    P2eNetMatchInfo info;
    P2eNetMatchConfig c = config(4, 0, 1);
    unsigned events;
    c.min_players = 2;
    c.join_ticks = 600;
    c.limit_ticks = 90 * 60;
    CHECK(p2e_netmatch_init(&m, &c));
    /* Two of four: waits 10 s for the others (the tick that sees the second counts as the first). */
    CHECK(run(&m, 600, S0 | S1, 0, 0) == 0 && state(&m) == P2E_NETMATCH_WAITING);
    run(&m, 1, S0 | S1, 0, 0);
    CHECK(state(&m) == P2E_NETMATCH_COUNTDOWN);
    /* Starting the wait again if one leaves. */
    run(&m, 1, S0, 0, 0);
    CHECK(state(&m) == P2E_NETMATCH_WAITING);
    run(&m, 1, S0 | S1 | S2 | S3, 0, 0);
    CHECK(state(&m) == P2E_NETMATCH_COUNTDOWN); /* every seat filled: no wait */
    CHECK(run(&m, 180, S0 | S1 | S2 | S3, 0, 0) == P2E_NETMATCH_BEGIN);
    p2e_netmatch_info(&m, &info);
    CHECK(info.state == P2E_NETMATCH_PLAYING && info.seconds == 90);
    CHECK(run(&m, 90 * 60 - 1, S0 | S1 | S2 | S3, 0, 0) == 0);
    p2e_netmatch_info(&m, &info);
    CHECK(info.seconds == 1);
    events = p2e_netmatch_tick(&m, S0 | S1 | S2 | S3, 0, 0);
    CHECK(events == (P2E_NETMATCH_FINISH | P2E_NETMATCH_TIME_UP) && state(&m) == P2E_NETMATCH_RESULTS);
    CHECK(m.timed_out == 1 && m.finished == 1);
    /* The game's own end on the same tick as the limit is the game's. */
    c.limit_ticks = 1;
    CHECK(p2e_netmatch_init(&m, &c));
    run(&m, 1, S0 | S1 | S2 | S3, 0, 0);
    run(&m, 180, S0 | S1 | S2 | S3, 0, 0);
    CHECK(p2e_netmatch_tick(&m, S0 | S1 | S2 | S3, 0, 1) == P2E_NETMATCH_FINISH && !m.timed_out);
}

static void text(void)
{
    P2eNetMatchInfo info = {0};
    char line[64];
    info.state = P2E_NETMATCH_WAITING;
    info.seated = S0;
    p2e_netmatch_text(&info, 0, 2, line, sizeof line);
    CHECK(!strcmp(line, "WAITING FOR PLAYERS  1 OF 2"));
    info.state = P2E_NETMATCH_READY;
    info.seated = S0 | S1;
    info.ready = S1;
    p2e_netmatch_text(&info, 0, 2, line, sizeof line);
    CHECK(strstr(line, "PRESS START"));
    p2e_netmatch_text(&info, 1, 2, line, sizeof line);
    CHECK(strstr(line, "READY"));
    info.state = P2E_NETMATCH_COUNTDOWN;
    info.seconds = 3;
    p2e_netmatch_text(&info, 0, 2, line, sizeof line);
    CHECK(!strcmp(line, "MATCH STARTS IN 3"));
    info.state = P2E_NETMATCH_PLAYING;
    info.seconds = 0;
    p2e_netmatch_text(&info, 0, 2, line, sizeof line);
    CHECK(!line[0]);
    info.seconds = 125;
    p2e_netmatch_text(&info, 0, 2, line, sizeof line);
    CHECK(!strcmp(line, "TIME 2:05"));
    info.state = P2E_NETMATCH_RESULTS;
    info.seconds = 7;
    p2e_netmatch_text(&info, 0, 2, line, 8); /* truncated, terminated */
    CHECK(strlen(line) == 7);
    info.state = 99;
    p2e_netmatch_text(&info, 0, 2, line, sizeof line);
    CHECK(!line[0]);
    p2e_netmatch_text(&info, 0, 2, line, 0);
    CHECK(!strcmp(p2e_netmatch_state_name(P2E_NETMATCH_COUNTDOWN), "countdown") &&
          !strcmp(p2e_netmatch_state_name(77), "unknown"));
}

int main(void)
{
    bounds();
    lifecycle();
    ready_check();
    leaving();
    between();
    clocks();
    text();
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    puts("netmatch ok");
    return 0;
}
