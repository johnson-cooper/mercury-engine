/* The dedicated server's configuration file (p2e/srvconfig.h). */
#include <stdio.h>
#include <string.h>

#include "p2e/srvconfig.h"

static int failures;

#define CHECK(condition)                                                    \
    do {                                                                    \
        if (!(condition)) {                                                 \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                     \
        }                                                                   \
    } while (0)

static int parse(P2eSrvConfig *c, const char *text, char *error)
{
    return p2e_srvconfig_parse(c, text, strlen(text), error);
}

/* Refused, naming `says`, and the settings untouched. */
static void refused(const char *text, const char *says, int line)
{
    P2eSrvConfig c, before;
    char error[P2E_SRVCONFIG_ERROR] = "";
    memset(&c, 0x5a, sizeof c);
    before = c;
    if (parse(&c, text, error) || !strstr(error, says) || memcmp(&c, &before, sizeof c)) {
        fprintf(stderr, "test_srvconfig.c:%d: \"%s\" gave \"%s\"\n", line, text, error);
        ++failures;
    }
}
#define REFUSED(text, says) refused(text, says, __LINE__)

int main(void)
{
    P2eSrvConfig c;
    char error[P2E_SRVCONFIG_ERROR];
    char big[P2E_SRVCONFIG_BYTES + 8];

    /* An empty file is every default. */
    CHECK(parse(&c, "", error) && !c.set);
    CHECK(c.address[0] == 127 && c.address[3] == 1 && c.port == 47800 && c.players == 2 && c.min_players == 0);
    CHECK(c.rotation_count == 0 && !c.ready && c.countdown_s == 5 && c.results_s == 10 && c.join_wait_s == 0);
    CHECK(c.score_limit == 0 && c.time_limit_s == 0 && c.stats_s == 10 && c.rejoin_s == 15 && !c.pak[0] && !c.log[0]);
    CHECK(c.log_bytes == 1048576u && c.ai == 0 && c.grace_s == 20);

    CHECK(parse(&c,
                "# a deployment\r\n"
                "address = 192.168.1.10\nport=47801  # the default is 47800\nplayers=4\nmin_players=2\n"
                "rotation=1, 2,3\nscore_limit=10\ntime_limit=300\nready=yes\ncountdown=7\nresults=12\n"
                "join_wait=20\nlog=logs/arena.log\nlog_bytes=65536\nstats=30\nrejoin=45\npak=GAME.PAK\nai=0\ngrace=45\n",
                error));
    CHECK(c.address[0] == 192 && c.address[3] == 10 && c.port == 47801 && c.players == 4 && c.min_players == 2);
    CHECK(c.rotation_count == 3 && c.rotation[0] == 1 && c.rotation[1] == 2 && c.rotation[2] == 3);
    CHECK(c.score_limit == 10 && c.time_limit_s == 300 && c.ready == 1 && c.countdown_s == 7 && c.results_s == 12);
    CHECK(c.join_wait_s == 20 && !strcmp(c.log, "logs/arena.log") && c.log_bytes == 65536 && c.stats_s == 30);
    CHECK(c.rejoin_s == 45 && !strcmp(c.pak, "GAME.PAK") && c.ai == 0 && c.grace_s == 45);
    CHECK(c.set == (1u << P2E_SRV_KEYS) - 1u);

    /* Booleans, ends and zero. */
    CHECK(parse(&c, "ready=on\n", error) && c.ready == 1);
    CHECK(parse(&c, "ready=0\n", error) && c.ready == 0 && (c.set & (1u << P2E_SRV_READY)));
    CHECK(parse(&c, "ready=no\nport=0\nstats=0\ntime_limit=3600\njoin_wait=0\n", error) && !c.port && !c.stats_s);
    CHECK(parse(&c, "rotation=8,8,8,8,8,8,8,8\n", error) && c.rotation_count == 8);
    CHECK(parse(&c, "players=1\n", error) && c.players == 1);
    CHECK(parse(&c, "\xef\xbb\xbfplayers=3", error) && c.players == 3);

    /* Every wrong value is refused with its line. */
    REFUSED("port=65536\n", "line 1: port");
    REFUSED("\n\nplayers=0\n", "line 3: players");
    REFUSED("players=5\n", "line 1: players");
    REFUSED("players=two\n", "players");
    REFUSED("players=\n", "players");
    REFUSED("players=4\nmin_players=5\n", "line 2: min_players");
    REFUSED("players=2\nmin_players=3\n", "min_players is more than players");
    REFUSED("min_players=2\nplayers=1\n", "line 1: min_players is more than players");
    REFUSED("address=localhost\n", "address");
    REFUSED("address=1.2.3\n", "address");
    REFUSED("address=256.1.1.1\n", "address");
    REFUSED("rotation=\n", "rotation");
    REFUSED("rotation=0\n", "rotation");
    REFUSED("rotation=1,,2\n", "rotation");
    REFUSED("rotation=1,2,3,4,5,6,7,8,9\n", "rotation");
    REFUSED("rotation=1,x\n", "rotation");
    REFUSED("rotation=65\n", "rotation");
    REFUSED("score_limit=0\n", "score_limit");
    REFUSED("score_limit=100\n", "score_limit");
    REFUSED("time_limit=3601\n", "time_limit");
    REFUSED("ready=maybe\n", "ready");
    REFUSED("countdown=0\n", "countdown");
    REFUSED("countdown=3601\n", "countdown");
    REFUSED("results=0\n", "results");
    REFUSED("join_wait=3601\n", "join_wait");
    REFUSED("stats=3601\n", "stats");
    REFUSED("rejoin=2\n", "rejoin");
    REFUSED("rejoin=3601\n", "rejoin");
    REFUSED("log_bytes=4095\n", "log_bytes");
    REFUSED("log_bytes=67108865\n", "log_bytes");
    REFUSED("log=\n", "log");
    REFUSED("pak=\n", "pak");
    REFUSED("ai=4\n", "ai is 0 to 3");
    REFUSED("ai=-1\n", "ai");
    REFUSED("grace=0\n", "grace");
    REFUSED("grace=601\n", "grace");
    REFUSED("players=2\nai=3\n", "line 2: players and ai");
    CHECK(parse(&c, "players=1\nai=3\ngrace=600\n", error) && c.players == 1 && c.ai == 3 && c.grace_s == 600);
    CHECK(parse(&c, "players=4\nai=0\n", error) && c.players == 4);
    /* No command or script; a path stays a path. */
    REFUSED("command=rm -rf /\n", "line 1: unknown setting");
    REFUSED("exec=x\n", "unknown setting");
    REFUSED("admin=1\n", "unknown setting");
    REFUSED("log=a\"b\n", "log");
    REFUSED("log=a|b\n", "log");
    REFUSED("log=a;b\n", "log");
    REFUSED("log=a`b\n", "log");
    REFUSED("log=a$b\n", "log");
    REFUSED("log=a<b\n", "log");
    REFUSED("pak=a&b\n", "pak");
    REFUSED("log=-rf\n", "log");
    CHECK(parse(&c, "log=C:\\servers\\arena.log\n", error) && !strcmp(c.log, "C:\\servers\\arena.log"));
    /* Shape. */
    REFUSED("players\n", "line 1: expected key=value");
    REFUSED("=4\n", "unknown setting");
    REFUSED("players=2\nplayers=3\n", "line 2: players is set twice");
    REFUSED("Players=2\n", "unknown setting");
    REFUSED("players=2 3\n", "players");
    /* Size and content. */
    memset(big, '#', sizeof big);
    big[sizeof big - 1u] = 0;
    CHECK(p2e_srvconfig_parse(&c, big, P2E_SRVCONFIG_BYTES, error));
    CHECK(!p2e_srvconfig_parse(&c, big, P2E_SRVCONFIG_BYTES + 1u, error) && strstr(error, "bytes"));
    CHECK(!p2e_srvconfig_parse(&c, "players=2\0\n", 11, error) && strstr(error, "plain text"));
    CHECK(!p2e_srvconfig_parse(NULL, "", 0, error) && !p2e_srvconfig_parse(&c, "", 0, NULL));
    CHECK(!p2e_srvconfig_parse(&c, NULL, 1, error));
    CHECK(p2e_srvconfig_parse(&c, NULL, 0, error));
    {
        char longpath[P2E_SRV_PATH + 40] = "log=";
        memset(longpath + 4, 'a', P2E_SRV_PATH + 20);
        longpath[4 + P2E_SRV_PATH + 20] = 0;
        CHECK(!parse(&c, longpath, error) && strstr(error, "line 1: log is"));
        longpath[4 + P2E_SRV_PATH - 1] = 0; /* the longest that fits, with its NUL */
        CHECK(parse(&c, longpath, error) && strlen(c.log) == P2E_SRV_PATH - 1u);
    }
    /* The message is bounded and terminated even for the longest line numbers. */
    {
        static char many[P2E_SRVCONFIG_BYTES];
        size_t n = 0;
        while (n + 2 < sizeof many) { many[n++] = '\n'; }
        many[n - 1] = 'x';
        CHECK(!p2e_srvconfig_parse(&c, many, n, error) && strlen(error) < P2E_SRVCONFIG_ERROR);
    }
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    puts("srvconfig ok");
    return 0;
}
