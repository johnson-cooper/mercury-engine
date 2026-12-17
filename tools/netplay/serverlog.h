/* The dedicated server's log: timestamped lines in a file that never grows
 * past its cap. When the file reaches half the cap it becomes `<path>.1`
 * (replacing the older one) and a new file starts, so the oldest data is the
 * first given up and the two files together stay within the cap. No player's
 * address is written. Host only. */
#ifndef P2E_NETPLAY_SERVERLOG_H
#define P2E_NETPLAY_SERVERLOG_H

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct ServerLog {
    FILE *file;
    char path[300];
    unsigned long bytes, half;
    unsigned long rotations, dropped;
    uint64_t start_us;
} ServerLog;

/* 1 if no log is wanted (path NULL) or the file opened. */
static int log_open(ServerLog *log, const char *path, unsigned long cap, uint64_t now_us)
{
    memset(log, 0, sizeof *log);
    log->start_us = now_us;
    if (!path) return 1;
    if (strlen(path) + 3 > sizeof log->path || cap < 4096u) return 0;
    snprintf(log->path, sizeof log->path, "%s", path);
    log->half = cap / 2u;
    log->file = fopen(log->path, "wb");
    return log->file != NULL;
}

static void log_rotate(ServerLog *log)
{
    char older[sizeof log->path + 3];
    fclose(log->file);
    snprintf(older, sizeof older, "%s.1", log->path);
    remove(older);
    rename(log->path, older);
    log->file = fopen(log->path, "wb");
    log->bytes = 0;
    ++log->rotations;
}

/* "2026-12-17T10:00:00Z +12.345 " then the text and a newline. */
static void log_line(ServerLog *log, uint64_t now_us, const char *format, ...)
{
    char text[480], stamp[64];
    time_t wall = time(NULL);
    struct tm utc;
    va_list args;
    int n, m;
    if (!log->file) return;
#ifdef _WIN32
    gmtime_s(&utc, &wall);
#else
    gmtime_r(&wall, &utc);
#endif
    m = (int)strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ", &utc);
    {
        const uint64_t up = now_us - log->start_us;
        snprintf(stamp + m, sizeof stamp - (size_t)m, " +%lu.%03lu ", (unsigned long)(up / 1000000u),
                 (unsigned long)(up / 1000u % 1000u));
    }
    va_start(args, format);
    n = vsnprintf(text, sizeof text - 1u, format, args);
    va_end(args);
    if (n < 0) return;
    if ((size_t)n > sizeof text - 2u) n = (int)sizeof text - 2u; /* a long line is cut, never overruns */
    text[n++] = '\n';
    if (log->bytes + strlen(stamp) + (size_t)n > log->half) {
        log_rotate(log);
        if (!log->file) return;
    }
    fputs(stamp, log->file);
    fwrite(text, 1, (size_t)n, log->file);
    fflush(log->file);
    log->bytes += (unsigned long)(strlen(stamp) + (size_t)n);
}

static void log_close(ServerLog *log)
{
    if (log->file) fclose(log->file);
    log->file = NULL;
}

#endif
