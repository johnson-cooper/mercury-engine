#ifndef PS2_ICON_H
#define PS2_ICON_H

#include <libmc.h>
#include <stdint.h>

#define ICON_NAME "crystal.icn"

// Original eight-facet crystal. Each triangle has a flat normal and a tint.
// ICN one-shape vertices, 4.12 positions/normals, constant UV on white.
typedef struct {
    int16_t position[4], normal[4], uv[2];
    uint8_t color[4];
} IconVertex;

#define FACET(a,b,c,x,y,z,r,g,h) \
    {a, {x,y,z,0}, {0,0}, {r,g,h,128}}, \
    {b, {x,y,z,0}, {0,0}, {r,g,h,128}}, \
    {c, {x,y,z,0}, {0,0}, {r,g,h,128}}
#define TOP    {0,-24576,0,4096}
#define BASE   {0,0,0,4096}
#define EAST   {9216,-12288,0,4096}
#define NORTH  {0,-12288,-9216,4096}
#define WEST   {-9216,-12288,0,4096}
#define SOUTH  {0,-12288,9216,4096}
static const struct {
    uint32_t magic, shapes, texture;
    float scale;
    uint32_t vertices;
    IconVertex mesh[24];
    uint32_t tag, length;
    float speed;
    uint32_t offset, tracks, shape, keys;
    float key[2][2];
    uint32_t compressed_size;
    uint16_t run, pixel;
} crystal __attribute__((aligned(64))) = {
    0x10000, 1, 15, 1.0f, 24, {
        FACET(TOP, EAST, SOUTH,   2559,-1919, 2559,  40,122,122),
        FACET(TOP, SOUTH, WEST,  -2559,-1919, 2559,  92,128,124),
        FACET(TOP, WEST, NORTH,  -2559,-1919,-2559,  30, 92,124),
        FACET(TOP, NORTH, EAST,   2559,-1919,-2559,  58,108,128),
        FACET(BASE, SOUTH, EAST,  2559, 1919, 2559,  22, 60,106),
        FACET(BASE, WEST, SOUTH, -2559, 1919, 2559,  32, 85,125),
        FACET(BASE, NORTH, WEST, -2559, 1919,-2559,  48, 42,108),
        FACET(BASE, EAST, NORTH,  2559, 1919,-2559,  32, 52,120)
    },
    1, 60, 1.0f, 0, 1, 0, 2, {{0,1}, {60,1}},
    4, 128 * 128, 0xffff
};
#undef FACET
#undef TOP
#undef BASE
#undef EAST
#undef NORTH
#undef WEST
#undef SOUTH

// Full-width Shift-JIS. One placeholder per unsupported UTF-8 character.
static unsigned sjis(unsigned char c)
{
    if (c >= 'A' && c <= 'Z') return 0x8260 + c - 'A';
    if (c >= 'a' && c <= 'z') return 0x8281 + c - 'a';
    if (c >= '0' && c <= '9') return 0x824f + c - '0';
    switch (c) {
    case ' ': return 0x8140;
    case ',': return 0x8143;
    case '.': return 0x8144;
    case ':': return 0x8146;
    case '!': return 0x8149;
    case '-': return 0x817c;
    case '+': return 0x817b;
    case '&': return 0x8195;
    case '\'': return 0x8166;
    default: return 0x8148;
    }
}

static void icon_info(mcIcon *info, const char *text)
{
    *info = (mcIcon){
        .head = {'P','S','2','D'}, .type = MCICON_TYPE_SAVED_DATA, .trans = 64,
        .bgCol = {{10,40,81,0}, {14,64,96,0}, {6,8,34,0}, {25,16,68,0}},
        .lightDir = {{0.6f,0.8f,0,0}, {-1,0,0,0}, {0,0,-1,0}},
        .lightCol = {{0.4f,0.4f,0.4f,0}, {0.2f,0.2f,0.3f,0}, {0.2f,0.3f,0.3f,0}},
        .lightAmbient = {0.65f,0.65f,0.65f,0},
        .view = ICON_NAME, .copy = ICON_NAME, .del = ICON_NAME
    };
    unsigned n = 0;
    if (!*text) text = "P2E";
    while (*text && n < 32) {
        unsigned code = sjis((unsigned char)*text++);
        while ((*text & 0xc0) == 0x80) ++text;
        info->title[n++] = (uint16_t)((code << 8) | (code >> 8));
    }
    info->nlOffset = n > 16 ? 32 : 2 * n;
}
#endif
