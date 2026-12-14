/* Sample Mercury Engine extension. What it prints appears in the editor's console.
       report scene scenes/name.p2scene    count what is in a scene
       report checksums folder-or-file     CRC-32 of an export, to compare copies
   The editor compiles this with its own compiler the first time it is needed. */
#include <ctype.h>
#include <string.h>

#include "args.h"

/* ---- Just enough JSON ---------------------------------------------------- */

typedef void (*Each)(const char *key, size_t length, const char *value);

static const char *spaces(const char *p)
{
    while (isspace((unsigned char)*p)) p++;
    return p;
}

/* p is at a quote; returns past the closing one, or NULL. */
static const char *string_end(const char *p)
{
    for (p++; *p; p++) {
        if (*p == '\\' && p[1]) p++;
        else if (*p == '"') return p + 1;
    }
    return NULL;
}

/* Calls `each` with every member of the object or array at p (key NULL in an
   array) and returns past the value, or NULL when it is not well formed. */
static const char *walk(const char *p, Each each, int depth)
{
    char close;
    if (!p || depth > 64) return NULL;
    p = spaces(p);
    if (*p == '"') return string_end(p);
    if (*p != '{' && *p != '[') { /* a number, true, false or null */
        while (*p && !strchr(",}]", *p)) p++;
        return p;
    }
    close = *p == '{' ? '}' : ']';
    p = spaces(p + 1);
    while (*p && *p != close) {
        const char *key = NULL;
        size_t length = 0;
        if (close == '}') {
            const char *end = *p == '"' ? string_end(p) : NULL;
            if (!end) return NULL;
            key = p + 1;
            length = (size_t)(end - p) - 2;
            p = spaces(end);
            if (*p != ':') return NULL;
            p = spaces(p + 1);
        }
        if (each) each(key, length, p);
        p = walk(p, NULL, depth + 1);
        if (!p) return NULL;
        p = spaces(p);
        if (*p == ',') p = spaces(p + 1);
    }
    return *p == close ? p + 1 : NULL;
}

static int is(const char *key, size_t length, const char *name)
{
    return key && length == strlen(name) && !memcmp(key, name, length);
}

/* ---- Scene report -------------------------------------------------------- */

#define KINDS 64
static struct {
    char name[48];
    int count;
} kinds[KINDS];
static int kind_count, entity_count;
static const char *scene_name = "?";
static int scene_name_length = 1;

static void component(const char *key, size_t length, const char *value)
{
    int i;
    (void)value;
    if (!key || length >= sizeof kinds[0].name) return;
    for (i = 0; i < kind_count; i++)
        if (is(key, length, kinds[i].name)) break;
    if (i == kind_count) {
        if (kind_count == KINDS) return;
        memcpy(kinds[kind_count++].name, key, length);
    }
    kinds[i].count++;
}

static void entity_member(const char *key, size_t length, const char *value)
{
    if (is(key, length, "components")) walk(value, component, 0);
}

static void entity(const char *key, size_t length, const char *value)
{
    (void)key, (void)length;
    entity_count++;
    walk(value, entity_member, 0);
}

static void scene_member(const char *key, size_t length, const char *value)
{
    if (is(key, length, "entities")) walk(value, entity, 0);
    if (is(key, length, "name") && *value == '"' && string_end(value)) {
        scene_name = value + 1;
        scene_name_length = (int)(string_end(value) - value) - 2;
    }
}

static int report_scene(const char *path)
{
    size_t size = 0;
    char *text = (char *)read_file(path, &size);
    int i;
    if (!text || !walk(text, scene_member, 0)) {
        fprintf(stderr, "Cannot read the scene %s\n", path);
        return 1;
    }
    printf("%.*s: %d entities\n", scene_name_length, scene_name, entity_count);
    for (;;) { /* most common first */
        int best = -1;
        for (i = 0; i < kind_count; i++)
            if (kinds[i].count && (best < 0 || kinds[i].count > kinds[best].count)) best = i;
        if (best < 0) return 0;
        printf("%5d %s\n", kinds[best].count, kinds[best].name);
        kinds[best].count = 0;
    }
}

/* ---- Checksums ----------------------------------------------------------- */

static int checksum(const char *path, const char *name, FILE *listing)
{
    FILE *file = open_file(path, "rb");
    unsigned int crc = 0xFFFFFFFFu;
    int c, bit;
    if (!file) return 0;
    while ((c = getc(file)) != EOF) {
        crc ^= (unsigned int)c;
        for (bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    fclose(file);
    fprintf(listing, "%08x  %s\n", crc ^ 0xFFFFFFFFu, name);
    return 1;
}

static int report_checksums(const char *target)
{
    static const char *const exported[] = {"GAME.ELF", "GAME.PAK", "README.TXT", "LICENSES.TXT"};
    char path[4096], listing_path[4096];
    const char *name = target;
    FILE *listing, *probe;
    size_t i;
    int folder;

    snprintf(path, sizeof path, "%s/GAME.ELF", target);
    probe = open_file(path, "rb");
    folder = probe != NULL;
    if (probe) fclose(probe);
    snprintf(listing_path, sizeof listing_path, folder ? "%s/CRC32SUMS.txt" : "%s.crc32", target);
    listing = open_file(listing_path, "w");
    if (!listing) {
        fprintf(stderr, "Cannot write %s\n", listing_path);
        return 1;
    }
    if (folder) {
        for (i = 0; i < sizeof exported / sizeof exported[0]; i++) {
            snprintf(path, sizeof path, "%s/%s", target, exported[i]);
            checksum(path, exported[i], listing);
        }
    } else {
        for (i = 0; target[i]; i++)
            if (target[i] == '/' || target[i] == '\\') name = target + i + 1;
        checksum(target, name, listing);
    }
    fclose(listing);
    printf("Wrote %s\n", listing_path);
    return 0;
}

static int run(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "scene")) return report_scene(argv[2]);
    if (argc == 3 && !strcmp(argv[1], "checksums")) return report_checksums(argv[2]);
    fprintf(stderr, "usage: report scene <file> | report checksums <folder or file>\n");
    return 1;
}
