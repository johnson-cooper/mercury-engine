/* Scripted input files and port discovery, shared by the netplay clients. */
#ifndef P2E_NETPLAY_SCRIPT_H
#define P2E_NETPLAY_SCRIPT_H

#include "host.h"

#define SCRIPT_LINES 256u

typedef struct Step {
    uint32_t ticks;
    P2eNetInputSample held;
} Step;

static Step script[SCRIPT_LINES];
static unsigned script_length;
/* 1 for a complete line, 0 for clean EOF, -1 for a malformed line or read error. */
static int read_line(FILE *file, char *line, size_t capacity)
{
    size_t length = 0;
    int ch;
    while ((ch = fgetc(file)) != EOF && ch != '\n') {
        if (!ch || length == capacity - 1u) return -1;
        line[length++] = (char)ch;
    }
    if (ch == EOF && ferror(file)) return -1;
    line[length] = '\0';
    return ch != EOF || length != 0;
}

static int parse_axis(const char *text, int16_t *axis)
{
    int negative = *text == '-';
    uint64_t magnitude;
    if (negative || *text == '+') ++text;
    if (!parse_number(text, 10, 32767, &magnitude)) return 0;
    *axis = (int16_t)(negative ? -(int)magnitude : (int)magnitude);
    return 1;
}

static int parse_step(char *line, Step *step)
{
    static const char whitespace[] = " \t\r\v\f";
    char *comment = strchr(line, '#');
    const char *token[6];
    uint64_t ticks, buttons;
    unsigned fields = 0;
    if (comment) *comment = '\0';
    line = strtok(line, whitespace);
    while (line && fields < 6) {
        token[fields++] = line;
        line = strtok(NULL, whitespace);
    }
    if (!fields) return 0;
    if (line || (fields != 2 && fields != 4 && fields != 6) ||
        !parse_number(token[0], 10, UINT32_MAX, &ticks) || !ticks ||
        !parse_number(token[1], 0, UINT16_MAX, &buttons) || (buttons & ~UINT64_C(0xfcf9))) return -1;
    if (fields >= 4 && (!parse_axis(token[2], &step->held.left_x) ||
                        !parse_axis(token[3], &step->held.left_y))) return -1;
    if (fields == 6 && (!parse_axis(token[4], &step->held.right_x) ||
                        !parse_axis(token[5], &step->held.right_y))) return -1;
    step->ticks = (uint32_t)ticks;
    step->held.buttons = (uint16_t)buttons;
    return 1;
}

static int load_script(const char *path)
{
    char line[256];
    FILE *file = fopen(path, "rb");
    int read;
    if (!file) return 0;
    while ((read = read_line(file, line, sizeof line)) == 1) {
        Step step;
        memset(&step, 0, sizeof step);
        int parsed = parse_step(line, &step);
        if (!parsed) continue;
        if (parsed < 0 || script_length == SCRIPT_LINES) break;
        script[script_length++] = step;
    }
    return fclose(file) == 0 && read == 0;
}

/* The port a server started alongside has written; 0 if none appears. */
static uint16_t read_port(const char *path)
{
    uint64_t start = host_us();
    do {
        FILE *file = fopen(path, "r");
        if (file) {
            char line[32];
            uint64_t port = 0;
            int got = read_line(file, line, sizeof line) == 1 &&
                      parse_number(line, 10, UINT16_MAX, &port) && port &&
                      fgetc(file) == EOF && !ferror(file);
            fclose(file);
            if (got) return (uint16_t)port;
        }
        host_sleep();
    } while (host_us() - start < 10u * 1000000u);
    return 0;
}

#endif
