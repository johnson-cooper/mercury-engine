#ifndef P2E_TEXT_TOKEN_H
#define P2E_TEXT_TOKEN_H

/* Returns the token length, or zero for a literal. Text is NUL terminated. */
static inline unsigned p2e_text_token(const char *text, unsigned *var)
{
    if (text[0] != '{') return 0;
    if ((text[1] == 'c' || text[1] == 't') && text[2] == '}') return 3;
    if (text[1] != 'v' || text[2] < '0' || text[2] > '9') return 0;
    *var = (unsigned)(text[2] - '0');
    if (text[3] == '}') return 4;
    if (text[3] < '0' || text[3] > '9' || text[4] != '}') return 0;
    *var = *var * 10u + (unsigned)(text[3] - '0');
    return 5;
}

#endif
