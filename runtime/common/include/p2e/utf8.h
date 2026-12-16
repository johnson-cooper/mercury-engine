#ifndef P2E_UTF8_H
#define P2E_UTF8_H

#include <stdint.h>

#define P2E_UTF8_INVALID 0xffffffffu

static inline int p2e_unicode_scalar(uint32_t code)
{
    return code <= 0x10ffffu && (code < 0xd800u || code > 0xdfffu);
}

/* Decode one code point from a bounded range. An invalid byte consumes one byte. */
static inline uint32_t p2e_utf8_next(const char **cursor, const char *end)
{
    const unsigned char *p = (const unsigned char *)*cursor;
    uint32_t code = *p;
    unsigned count, i;
    ++*cursor;
    if (code < 0x80u) return code;
    if (code < 0xc2u || code > 0xf4u) return P2E_UTF8_INVALID;
    count = code < 0xe0u ? 2u : code < 0xf0u ? 3u : 4u;
    if (end - *cursor < (int)count - 1) return P2E_UTF8_INVALID;
    code &= 0x7fu >> count;
    for (i = 1; i < count; ++i) {
        if ((p[i] & 0xc0u) != 0x80u) return P2E_UTF8_INVALID;
        code = (code << 6) | (p[i] & 0x3fu);
    }
    if ((count == 3u && code < 0x800u) || (count == 4u && code < 0x10000u) || !p2e_unicode_scalar(code))
        return P2E_UTF8_INVALID;
    *cursor += count - 1u;
    return code;
}

#endif
