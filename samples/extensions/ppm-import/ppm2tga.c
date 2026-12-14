/* Sample Mercury Engine importer: ppm2tga input.ppm output.tga
   The editor compiles this with its own compiler the first time it is needed. */
#include <ctype.h>
#include <string.h>

#include "args.h"

/* The next number of the header, past spaces and # comments; -1 if there is none. */
static long number(const unsigned char **at)
{
    const unsigned char *p = *at;
    long value = 0;
    while (isspace(*p) || *p == '#') {
        if (*p == '#')
            while (*p && *p != '\n') p++;
        else
            p++;
    }
    if (!isdigit(*p)) return -1;
    while (isdigit(*p) && value < 100000) value = value * 10 + (*p++ - '0');
    *at = p;
    return value;
}

static int fail(const char *why)
{
    fprintf(stderr, "%s\n", why);
    return 1;
}

static int run(int argc, char **argv)
{
    unsigned char *data, header[18] = {0};
    const unsigned char *p;
    size_t size = 0, bytes, i;
    long width, height, maximum;
    FILE *out;

    if (argc != 3) return fail("usage: ppm2tga input.ppm output.tga");
    data = read_file(argv[1], &size);
    if (!data) return fail("Cannot read the image.");
    if (size < 2 || data[0] != 'P' || data[1] != '6') return fail("Not a binary PPM (P6) file.");
    p = data + 2;
    width = number(&p);
    height = number(&p);
    maximum = number(&p);
    if (width < 1 || height < 1 || width > 1024 || height > 1024 || maximum != 255 || !isspace(*p))
        return fail("Only 8-bit images up to 1024x1024 are supported.");
    p++;
    bytes = (size_t)width * (size_t)height * 3;
    if ((size_t)(data + size - p) < bytes) return fail("The file is shorter than its header says.");

    /* Uncompressed true colour, 24 bits, rows from the top. */
    header[2] = 2;
    header[12] = width & 255;
    header[13] = width >> 8;
    header[14] = height & 255;
    header[15] = height >> 8;
    header[16] = 24;
    header[17] = 0x20;
    out = open_file(argv[2], "wb");
    if (!out) return fail("Cannot write the texture.");
    fwrite(header, 1, sizeof header, out);
    for (i = 0; i < bytes; i += 3) { /* TGA stores blue first */
        const unsigned char pixel[3] = {p[i + 2], p[i + 1], p[i]};
        fwrite(pixel, 1, 3, out);
    }
    if (fclose(out)) return fail("Cannot write the texture.");
    printf("%ldx%ld texture\n", width, height);
    return 0;
}
