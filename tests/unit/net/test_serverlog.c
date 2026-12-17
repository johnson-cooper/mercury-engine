/* The server log (tools/netplay/serverlog.h): bounded in size over any number of lines, two files that
 * rotate, whole timestamped lines, and a cap and a path that are refused when they cannot work. */
#include "../../../tools/netplay/serverlog.h"

#include <stdlib.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "test_serverlog.c:%d: %s\n", __LINE__, #x); ++failures; } } while (0)

static long size_of(const char *path)
{
    long n;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fclose(f);
    return n;
}

/* Every line begins with an ISO UTC time and "+seconds", and ends with a newline. */
static int whole_lines(const char *path)
{
    char line[600];
    int lines = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        const size_t n = strlen(line);
        if (!n || line[n - 1] != '\n' || line[4] != '-' || line[10] != 'T' || line[19] != 'Z' || line[21] != '+') {
            fclose(f);
            return 0;
        }
        ++lines;
    }
    fclose(f);
    return lines;
}

int main(void)
{
    ServerLog log;
    const char *path = "test_serverlog.tmp.log", *older = "test_serverlog.tmp.log.1";
    char big[2000];
    unsigned i;
    remove(path);
    remove(older);

    /* No log wanted; a cap that is too small; a path too long. */
    CHECK(log_open(&log, NULL, 0, 0) && !log.file);
    log_line(&log, 5, "nowhere");
    CHECK(!log_open(&log, path, 100, 0));
    {
        char longpath[400];
        memset(longpath, 'a', sizeof longpath);
        longpath[sizeof longpath - 1u] = 0;
        CHECK(!log_open(&log, longpath, 4096, 0));
    }

    /* Many lines against a cap of 4096: the two files never hold more than the cap. */
    CHECK(log_open(&log, path, 4096, 1000000));
    for (i = 0; i < 400; ++i) {
        log_line(&log, 1000000u + i * 250000u, "match %u begins on map %u with %u of %u seated", i, i % 2u + 1u, 3u, 4u);
        CHECK(size_of(path) + (size_of(older) > 0 ? size_of(older) : 0) <= 4096);
    }
    CHECK(log.rotations > 10);
    CHECK(size_of(path) > 0 && size_of(path) <= 2048 && size_of(older) > 0 && size_of(older) <= 2048);
    CHECK(whole_lines(path) > 0 && whole_lines(older) > 0);

    /* A line longer than its buffer is cut, not overrun, and still ends in a newline. */
    memset(big, 'x', sizeof big);
    big[sizeof big - 1u] = 0;
    log_line(&log, 2000000000u, "%s", big);
    log_close(&log);
    CHECK(whole_lines(path) > 0);
    CHECK(size_of(path) <= 2048);

    remove(path);
    remove(older);
    if (!failures) printf("serverlog ok\n");
    return failures ? 1 : 0;
}
