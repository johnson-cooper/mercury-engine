#ifndef P2E_TEXT_TOKEN_H
#define P2E_TEXT_TOKEN_H

#include <stdint.h>

/* Story tokens always use four source bytes. */
static inline unsigned p2e_data_token(const char *text)
{
    if (text[0] != '{' || !text[1] || !text[2] || text[3] != '}') return 0;
    if (text[1] == 'd' && (text[2] == 's' || text[2] == 't' || (text[2] >= '1' && text[2] <= '4'))) return 4;
    if (text[1] == 'j' && text[2] >= '1' && text[2] <= '4') return 4;
    if (text[1] == 'n' && text[2] >= '1' && text[2] <= '8') return 4;
    return 0;
}

/* Returns the token length, or zero for a literal. Text is NUL terminated.
 * Supports {c}, {t}, and 1..4-digit variable indices {v0}..{v9999}. */
static inline unsigned p2e_text_token(const char *text, unsigned *var)
{
    unsigned v = 0, i = 2;
    if (text[0] != '{') return 0;
    if ((text[1] == 'c' || text[1] == 't') && text[2] == '}') return 3;
    if (text[1] != 'v' || text[2] < '0' || text[2] > '9') return 0;
    while (i < 6u && text[i] >= '0' && text[i] <= '9') {
        v = v * 10u + (unsigned)(text[i] - '0');
        i++;
    }
    if (text[i] != '}') return 0;
    *var = v;
    return i + 1u;
}

/* Runtime UI binding token: {ui:<key>} where <key> is 1..48 printable ASCII
 * characters without spaces or braces. Hashes <key> with FNV-1a (p2e_hash). */
static inline unsigned p2e_ui_token(const char *text, uint32_t *key)
{
    uint32_t h = 2166136261u;
    unsigned i = 4;
    if (text[0] != '{' || text[1] != 'u' || text[2] != 'i' || text[3] != ':') return 0;
    while (i < 52u && text[i] && text[i] != '}') {
        const unsigned char c = (unsigned char)text[i];
        if (c <= 0x20u || c >= 0x7Fu || c == '{') return 0;
        h = (h ^ c) * 16777619u;
        i++;
    }
    if (i == 4u || text[i] != '}') return 0;
    if (key) *key = h;
    return i + 1u;
}

#endif
